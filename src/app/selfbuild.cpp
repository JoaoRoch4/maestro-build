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

// A command as it runs from where: here, in Termux, or in the container
// (proot-distro login <distro> [--user <user>] -- <command>), with Termux's
// PATH, where proot-distro is.
struct SelfRoute {
  SelfShell shell;
  std::vector<std::string> (*wrap)(const PhoneAccess& access,
                                   const ProotPlace& proot,
                                   std::vector<std::string> argv);
};

constexpr auto kSelfRoutes = std::to_array<SelfRoute>({
    {SelfShell::kHere, [](const PhoneAccess&, const ProotPlace&,
                          std::vector<std::string> argv) { return argv; }},
    {SelfShell::kTermux,
     [](const PhoneAccess& access, const ProotPlace&,
        std::vector<std::string> argv) {
       return termux(access, std::move(argv));
     }},
    {SelfShell::kProot,
     [](const PhoneAccess& access, const ProotPlace& proot,
        std::vector<std::string> argv) {
       std::vector<std::string> login = {"proot-distro", "login", proot.distro};
       if (!proot.user.empty()) {
         login.insert(login.end(), {"--user", proot.user});
       }
       login.emplace_back("--");
       login.insert(login.end(), std::make_move_iterator(argv.begin()),
                    std::make_move_iterator(argv.end()));
       return termux(access, std::move(login));
     }},
});

}  // namespace

std::optional<ProotPlace> proot_place(const fs::path& folder) {
  // The words of folder, the last `proot-distro/containers/<distro>/rootfs`
  // among them ending Termux's part.
  const std::vector<fs::path> words(folder.begin(), folder.end());
  std::optional<std::size_t> rootfs;
  for (std::size_t at = 3; at < words.size(); ++at) {
    if (words[at] == "rootfs" && words[at - 2] == "containers" &&
        words[at - 3] == "proot-distro") {
      rootfs = at;
    }
  }
  if (!rootfs) return std::nullopt;
  ProotPlace place{.distro = words[*rootfs - 1].string(),
                   .user = {},
                   .inside = fs::path("/")};
  for (std::size_t at = *rootfs + 1; at < words.size(); ++at) {
    place.inside /= words[at];
  }
  if (words.size() > *rootfs + 2 && words[*rootfs + 1] == "home") {
    place.user = words[*rootfs + 2].string();
  }
  return place;
}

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
  // Appended: Resume in the window starts the same build on the same log.
  std::ofstream file(log, std::ios::app);
  // Each line on the terminal and in the log, as it comes.
  auto say = [&](std::string_view line) {
    out_ << line << std::flush;
    file << line << std::flush;
  };
  // Where the commands run, and the sources as they see them.
  ProotPlace proot{.distro = {}, .user = {}, .inside = source_};
  if (preset_.shell == SelfShell::kProot) {
    const std::optional<ProotPlace> found = proot_place(source_);
    if (!found) {
      say(std::format(
          "({} is in no proot-distro container: build the proot's maestro "
          "from the container, with maestro self)\n== exit 127\n",
          source_.string()));
      return 127;
    }
    proot = *found;
  }
  const SelfRoute& route =
      *std::ranges::find(kSelfRoutes, preset_.shell, &SelfRoute::shell);
  // One step: its command shown, its lines said, its exit code.
  auto step = [&](std::vector<std::string> argv) {
    std::string shown;
    for (const std::string& word : argv) {
      shown += (shown.empty() ? "" : " ") + word;
    }
    say(std::format("== {}\n", shown));
    const auto code =
        runner_.stream(route.wrap(access_, proot, std::move(argv)), say);
    if (!code) {
      say(std::format("({})\n", code.error()));
      return 127;
    }
    return *code;
  };
  const auto folder_of = [&](SelfFolder folder) {
    return folder == SelfFolder::kTests ? preset_.tests_dir : preset_.build_dir;
  };
  const auto place = [&](SelfFolder folder) {
    return SelfPlace{
        folder == SelfFolder::kTests ? preset_.tests_name : preset_.name,
        (proot.inside / folder_of(folder)).string(), proot.inside.string(),
        std::to_string(kJobs)};
  };

  int code = 0;
  for (const SelfStage& stage : kSelfStages) {
    const bool skipped_tests =
        stage.folder == SelfFolder::kTests && tests_ == SelfTests::kSkip;
    const SelfPlace at = place(stage.folder);
    // The cache as maestro sees it (in the container's rootfs, from Termux).
    const bool configured =
        stage.configures &&
        fs::exists(source_ / folder_of(stage.folder) / "CMakeCache.txt", error);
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
