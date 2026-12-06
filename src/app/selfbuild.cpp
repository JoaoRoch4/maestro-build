// SPDX-License-Identifier: BSD-3-Clause

#include "selfbuild.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// The two build folders of `maestro self`: the tests' own (the user,
// 2026-12-06: "todos os testes tem que ter build propria") and the
// program's, which is installed.
enum class SelfFolder : std::uint8_t { kTests, kProgram };

// What a stage's command needs: its folder's preset and path, maestro's
// sources and the jobs.
struct SelfPlace {
  std::string_view preset;
  std::string build;
  std::string source;
  std::string jobs;
};

// One stage of the chain: its folder, its command, whether it only runs in
// a folder with no CMakeCache.txt yet (a configure), and whether it is the
// install (the running binary moved aside around it).
struct SelfStage {
  SelfFolder folder;
  bool configures;
  bool installs;
  std::vector<std::string> (*argv)(const SelfPlace& at);
};

// CLAUDE.md's chain (rule 5), in order, each stage only after the one
// before it passed: the tests' configure, build and ctest (only for `maestro
// self test`), then the program's configure, build and install. A ctest
// that finds no test fails (--no-tests=error): a folder without tests is no
// proof.
constexpr auto kSelfStages = std::to_array<SelfStage>({
    {SelfFolder::kTests, true, false,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"env",   "-C",       at.source,
               "cmake", "--preset", std::string(at.preset)};
     }},
    {SelfFolder::kTests, false, false,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"cmake", "--build", at.build, "-j", at.jobs};
     }},
    {SelfFolder::kTests, false, false,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"ctest", "--test-dir", at.build,
               "-j",    at.jobs,      "--no-tests=error"};
     }},
    {SelfFolder::kProgram, true, false,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"env",   "-C",       at.source,
               "cmake", "--preset", std::string(at.preset)};
     }},
    {SelfFolder::kProgram, false, false,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"cmake", "--build", at.build, "-j", at.jobs};
     }},
    {SelfFolder::kProgram, false, true,
     [](const SelfPlace& at) -> std::vector<std::string> {
       return {"cmake", "--install", at.build};
     }},
});

}  // namespace

SelfBuild::SelfBuild(Runner& runner, PhoneAccess access, SelfPreset preset,
                     SelfTests tests, fs::path source, fs::path self,
                     std::ostream& out)
    : runner_(runner),
      access_(access),
      preset_(preset),
      tests_(tests),
      source_(std::move(source)),
      self_(std::move(self)),
      out_(out) {}

fs::path SelfBuild::log_path(std::time_t now) const {
  std::tm local{};
  localtime_r(&now, &local);
  std::array<char, 32> stamp{};
  const std::size_t size =
      std::strftime(stamp.data(), stamp.size(), "%Y%m%d-%H%M%S", &local);
  return source_ / "logs" /
         std::format("self-{}.log", std::string_view(stamp.data(), size));
}

int SelfBuild::run(const fs::path& log) {
  std::error_code error;
  fs::create_directories(log.parent_path(), error);
  std::ofstream file(log);
  // Each line on the terminal and in the log, as it comes.
  auto say = [&](std::string_view line) {
    out_ << line << std::flush;
    file << line << std::flush;
  };
  // One step: its command shown, its lines said, its exit code.
  auto step = [&](std::vector<std::string> argv) {
    std::string shown;
    for (const std::string& word : argv) {
      shown += (shown.empty() ? "" : " ") + word;
    }
    say(std::format("== {}\n", shown));
    const auto code = runner_.stream(
        preset_.in_termux ? termux(access_, std::move(argv)) : std::move(argv),
        say);
    if (!code) {
      say(std::format("({})\n", code.error()));
      return 127;
    }
    return *code;
  };
  const auto place = [&](SelfFolder folder) {
    const bool tests = folder == SelfFolder::kTests;
    return SelfPlace{
        tests ? preset_.tests_name : preset_.name,
        (source_ / (tests ? preset_.tests_dir : preset_.build_dir)).string(),
        source_.string(), std::to_string(kJobs)};
  };

  int code = 0;
  for (const SelfStage& stage : kSelfStages) {
    const bool skipped_tests =
        stage.folder == SelfFolder::kTests && tests_ == SelfTests::kSkip;
    const SelfPlace at = place(stage.folder);
    const bool configured =
        stage.configures &&
        fs::exists(fs::path(at.build) / "CMakeCache.txt", error);
    if (skipped_tests || configured) continue;
    const auto command = [&] { return step(stage.argv(at)); };
    code =
        stage.installs ? install_over_self(at.build, command, say) : command();
    if (code != 0) break;
  }
  say(std::format("== exit {}\n", code));
  return code;
}

int SelfBuild::install_over_self(
    const fs::path& build, const std::function<int()>& install,
    const std::function<void(std::string_view)>& say) {
  // The running binary renamed out of the install's way (a rename works
  // while it runs, a write doesn't); the build folder's own is the one the
  // install copies, so it stays.
  std::error_code error;
  const fs::path aside = self_.string() + ".old";
  const fs::path relative = self_.lexically_relative(build);
  const bool in_build = !relative.empty() && *relative.begin() != "..";
  bool moved = false;
  if (!in_build && fs::is_regular_file(self_, error)) {
    fs::rename(self_, aside, error);
    moved = !error;
  }
  const int code = install();
  if (!moved) return code;
  if (code == 0 && fs::exists(self_, error)) {
    fs::remove(aside, error);
    return code;
  }
  fs::rename(aside, self_, error);
  if (code == 0) {
    say(std::format("(the install didn't write {}: it stays)\n",
                    self_.string()));
  }
  return code;
}

}  // namespace maestro
