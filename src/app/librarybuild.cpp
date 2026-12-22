// SPDX-License-Identifier: BSD-3-Clause

#include "librarybuild.h"

#include <PCH.h>

#include "options.h"
#include "runs.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kLibsFolder = "libs";
constexpr std::string_view kPidMark = ".maestro-pid";
constexpr std::string_view kTriedMark = ".maestro-tried";
constexpr std::string_view kBuiltMark = ".maestro-built";

// How long LibraryRuns keeps a state it read.
constexpr std::chrono::seconds kStateKept{2};

// A folder or a file that is no source of a library.
bool passed_over(const fs::path& path) {
  static constexpr auto kLeft = std::to_array<std::string_view>(
      {"libs", "deps", "logs", "vcpkg_installed", "__pycache__"});
  const std::string name = path.filename().string();
  // compile_commands.json links to the last build's, or is a copy of it.
  return name.starts_with('.') || name.starts_with("build-") ||
         name == "build" || name == "compile_commands.json" ||
         path.extension() == ".md" || std::ranges::contains(kLeft, name);
}

// An empty file in libs/ dated date. Without it (a full disk) the library
// only looks outdated.
void mark(const fs::path& project, std::string_view name,
          fs::file_time_type date) {
  std::error_code error;
  fs::create_directories(project / kLibsFolder, error);
  const fs::path file = project / kLibsFolder / name;
  std::ofstream(file, std::ios::trunc).close();
  fs::last_write_time(file, date, error);
}

// Whether that mark is at least as new as date.
bool marked(const fs::path& project, std::string_view name,
            fs::file_time_type date) {
  std::error_code error;
  const fs::file_time_type mark =
      fs::last_write_time(project / kLibsFolder / name, error);
  return !error && mark >= date;
}

// The maestro compiling project now: its pid, still a `maestro libs`.
std::optional<pid_t> builder(const fs::path& project,
                             const LibraryBuild::Hooks& hooks) {
  std::ifstream file(project / kLibsFolder / kPidMark);
  pid_t pid = 0;
  if (!(file >> pid) || pid <= 0) return std::nullopt;
  using std::string_view_literals::operator""sv;
  // A pid left by a killed one may be another program's by now.
  if (!hooks.cmdline_of(pid).contains("\0libs\0"sv)) return std::nullopt;
  return pid;
}

}  // namespace

LibraryBuild::Hooks LibraryBuild::system_hooks() {
  return {
      .cmdline_of = &Runs::proc_cmdline,
      .stop =
          [](pid_t pid) {
            // Its group has cmake, ninja and clang; only when it leads one.
            return ::getpgid(pid) == pid ? ::killpg(pid, SIGTERM) == 0
                                         : ::kill(pid, SIGTERM) == 0;
          },
  };
}

LibraryBuild::LibraryBuild(Runner& runner, PhoneAccess access,
                           std::ostream& out, Hooks hooks)
    : runner_(runner), access_(access), out_(out), hooks_(hooks) {}

fs::path LibraryBuild::log_path(const fs::path& project) {
  return project / kLibsFolder / "maestro-build.log";
}

fs::file_time_type LibraryBuild::newest_source(const fs::path& project) {
  fs::file_time_type newest = fs::file_time_type::min();
  std::error_code error;
  fs::recursive_directory_iterator entry(
      project, fs::directory_options::skip_permission_denied, error);
  for (; !error && entry != fs::recursive_directory_iterator();
       entry.increment(error)) {
    std::error_code gone;
    if (passed_over(entry->path())) {
      entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_symlink(gone) || !entry->is_regular_file(gone)) continue;
    const fs::file_time_type date = entry->last_write_time(gone);
    if (!gone) newest = std::max(newest, date);
  }
  return newest;
}

LibraryState LibraryBuild::state(const fs::path& project, const Hooks& hooks) {
  if (builder(project, hooks)) return LibraryState::kBuilding;
  const fs::file_time_type newest = newest_source(project);
  if (marked(project, kBuiltMark, newest)) return LibraryState::kBuilt;
  if (marked(project, kTriedMark, newest)) return LibraryState::kFailed;
  return LibraryState::kOutdated;
}

void LibraryBuild::stop(const fs::path& project, const Hooks& hooks) {
  const std::optional<pid_t> pid = builder(project, hooks);
  if (!pid) return;
  // One still waiting its turn wasn't tried yet, but is stopped too.
  mark(project, kTriedMark, newest_source(project));
  static_cast<void>(hooks.stop(*pid));  // Gone meanwhile: ended all the same.
}

std::expected<std::vector<fs::path>, std::string> LibraryBuild::choose(
    const fs::path& folder, const std::vector<std::string>& names,
    const Hooks& hooks) {
  std::vector<KnownProject> known = known_projects(folder);
  std::erase_if(known, [](const KnownProject& project) {
    return project.kind != ProjectKind::kLibrary;
  });
  std::vector<fs::path> chosen;
  for (const std::string& name : names) {
    const auto found = std::ranges::find(known, name, &KnownProject::name);
    if (found == known.end()) {
      return std::unexpected(std::format(
          "libs: {} is no library in {} (a build.py that fills libs/)", name,
          folder.string()));
    }
    chosen.push_back(found->path);
  }
  if (!names.empty()) return chosen;
  for (const KnownProject& project : known) {
    if (state(project.path, hooks) == LibraryState::kOutdated) {
      chosen.push_back(project.path);
    }
  }
  return chosen;
}

int LibraryBuild::run(const std::vector<fs::path>& projects) {
  std::vector<fs::path> mine;
  for (const fs::path& project : projects) {
    if (builder(project, hooks_)) {
      out_ << std::format("{}: already being compiled\n",
                          project.filename().string());
      continue;
    }
    // All of them now: one waiting its turn is taken too.
    std::error_code error;
    fs::create_directories(project / kLibsFolder, error);
    std::ofstream(project / kLibsFolder / kPidMark) << ::getpid() << '\n';
    mine.push_back(project);
  }
  int first_failure = 0;
  for (const fs::path& project : mine) {
    const int code = build(project);
    std::error_code error;
    fs::remove(project / kLibsFolder / kPidMark, error);
    if (first_failure == 0) first_failure = code;
  }
  return first_failure;
}

int LibraryBuild::build(const fs::path& project) {
  // Read before the build: an edit made while it runs leaves it outdated.
  const fs::file_time_type sources = newest_source(project);
  mark(project, kTriedMark, sources);
  std::ofstream log(log_path(project), std::ios::trunc);
  auto say = [&](std::string_view line) {
    out_ << line << std::flush;
    log << line << std::flush;
  };
  std::error_code error;
  fs::current_path(project, error);
  if (error) {
    say(std::format("can't go to {}: {}\n== exit 127\n", project.string(),
                    error.message()));
    return 127;
  }
  std::vector<std::string> argv = {"python3", "build.py", "--type", "release"};
  // vkl's build.py also builds its tests, unless told; owl-stl's has none.
  std::ifstream in(project / "build.py");
  const std::string script{std::istreambuf_iterator<char>(in), {}};
  if (script.contains("\"--no-tests\"")) argv.emplace_back("--no-tests");
  say(std::format("== {}: {}\n", project.filename().string(),
                  shell_join(argv)));
  if (!access_.on_pc) argv = termux(access_, std::move(argv));
  const std::expected<int, std::string> ran = runner_.stream(argv, say);
  if (!ran) say(std::format("({})\n", ran.error()));
  const int code = ran ? *ran : 127;
  if (code == 0) mark(project, kBuiltMark, sources);
  say(std::format("== exit {}\n", code));
  return code;
}

LibraryRuns::LibraryRuns(Runner& runner, fs::path maestro,
                         LibraryBuild::Hooks hooks)
    : runner_(runner), maestro_(std::move(maestro)), hooks_(hooks) {}

LibraryState LibraryRuns::state(const fs::path& project) {
  const auto now = std::chrono::steady_clock::now();
  const auto found = known_.find(project);
  if (found != known_.end() && now - found->second.at < kStateKept) {
    return found->second.state;
  }
  const LibraryState state = LibraryBuild::state(project, hooks_);
  known_[project] = {.state = state, .at = now};
  return state;
}

std::optional<std::string> LibraryRuns::start(
    const std::vector<fs::path>& projects) {
  std::vector<std::string> argv = {maestro_.string(), "libs"};
  for (const fs::path& project : projects) {
    argv.push_back(project.filename().string());
  }
  const std::expected<pid_t, std::string> started = runner_.start(argv);
  if (!started) return started.error();
  // Said at once: the process writes its pid a moment later.
  for (const fs::path& project : projects) {
    known_[project] = {.state = LibraryState::kBuilding,
                       .at = std::chrono::steady_clock::now()};
  }
  return std::nullopt;
}

void LibraryRuns::stop(const fs::path& project) {
  LibraryBuild::stop(project, hooks_);
  known_.clear();
}

}  // namespace maestro
