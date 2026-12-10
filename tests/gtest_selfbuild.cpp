// SPDX-License-Identifier: BSD-3-Clause

// maestro self (selfbuild.h): the chain in order and stopped at a failure,
// the tests' own build and ctest only for `maestro self test` and before
// anything is installed, the log ending with its exit, and the running
// binary moved aside for the install and put back when the install fails.
// No program runs: the runner answers, and its install writes the new
// binary as CMake's would.

#include <PCH.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "phone.h"
#include "selfbuild.h"
#include "selfwindow.h"

namespace {

namespace fs = std::filesystem;

using maestro::Captured;
using maestro::PhoneAccess;
using maestro::SelfBuild;
using maestro::SelfPreset;
using maestro::SelfTests;
using testing::ElementsAre;
using testing::HasSubstr;

const PhoneAccess kNative{false, false};

std::string read_file(const fs::path& file) {
  std::ifstream in(file);
  return {std::istreambuf_iterator<char>(in), {}};
}

void write_file(const fs::path& file, std::string_view text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file) << text;
}

// Says one line for each command and answers 0, except the one whose words
// hold fail_on; the install writes installs_to.
class StepRunner : public maestro::Runner {
 public:
  std::vector<std::string> ran;  // Each command's step: configure, build…
  std::vector<std::vector<std::string>> argvs;  // Each command, whole.
  std::string fail_on;
  fs::path installs_to;

  std::expected<int, std::string> run(
      const std::vector<std::string>&) override {
    return 0;
  }
  std::expected<Captured, std::string> capture(
      const std::vector<std::string>&) override {
    return Captured{0, ""};
  }
  std::expected<int, std::string> stream(
      const std::vector<std::string>& argv,
      const std::function<void(std::string_view)>& on_line) override {
    argvs.push_back(argv);
    std::string line;
    for (const std::string& word : argv) line += word + " ";
    const std::string step = line.contains("--preset")    ? "configure"
                             : line.contains("--build")   ? "build"
                             : line.contains("ctest")     ? "test"
                             : line.contains("--install") ? "install"
                                                          : "?";
    ran.push_back(step);
    on_line(step + " says hi\n");
    if (!fail_on.empty() && line.contains(fail_on)) return 2;
    if (step == "install" && !installs_to.empty())
      write_file(installs_to, "new");
    return 0;
  }
  void sleep(int) override {}
};

class SelfBuildTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ =
        fs::temp_directory_path() / std::format("maestro-self-{}", getpid());
    fs::remove_all(root_);
    source_ = root_ / "maestro-build";
    self_ = root_ / "bin" / "maestro";
    fs::create_directories(source_);
    write_file(self_, "old");
  }
  void TearDown() override { fs::remove_all(root_); }

  int run(SelfTests tests, SelfPreset preset = SelfBuild::kTermux) {
    SelfBuild build(runner_, kNative, preset, tests, source_, self_, out_);
    log_ = build.log_path(0);
    return build.run(log_);
  }
  // A folder already configured: its configure is skipped.
  void configured(std::string_view folder) {
    write_file(source_ / folder / "CMakeCache.txt", "");
  }

  fs::path root_;
  fs::path source_;
  fs::path self_;
  fs::path log_;
  StepRunner runner_;
  std::ostringstream out_;
};

using Argv = std::vector<std::string>;

// `maestro self`: the program only (the user, 2026-12-06: "primeiro tira os
// testes da build padrao").
TEST_F(SelfBuildTest, SelfBuildsAndInstallsTheProgramWithoutTheTests) {
  runner_.installs_to = self_;
  EXPECT_EQ(run(SelfTests::kSkip), 0);
  // No cache yet: configured first.
  EXPECT_THAT(runner_.ran, ElementsAre("configure", "build", "install"));
  EXPECT_EQ(log_.parent_path(), source_ / "logs");
  EXPECT_TRUE(log_.filename().string().starts_with("self-"));
  const std::string logged = read_file(log_);
  // Each command, then its lines. Only the command's end is checked: from
  // the container termux() wraps it in `env PATH=…`, on Termux it doesn't.
  EXPECT_THAT(logged, HasSubstr("cmake --preset termux\nconfigure says hi\n"));
  EXPECT_THAT(logged, HasSubstr("build says hi\n"));
  EXPECT_FALSE(logged.contains("ctest"));
  EXPECT_TRUE(logged.ends_with("== exit 0\n"));
  EXPECT_EQ(out_.str(), logged);
  EXPECT_EQ(read_file(self_), "new");
  EXPECT_FALSE(fs::exists(self_.string() + ".old"));
}

// `maestro self test` (the same day: "adiciona um maestro self test que
// compila com os testes"; "todos os testes tem que ter build propria"):
// the tests' own preset and folder, built and run, before the program's.
TEST_F(SelfBuildTest, SelfTestRunsTheTestsInTheirOwnFolderFirst) {
  runner_.installs_to = self_;
  EXPECT_EQ(run(SelfTests::kFirst, SelfBuild::kFedora), 0);
  const std::string tests = (source_ / "build-fedora-tests").string();
  const std::string build = (source_ / "build-fedora").string();
  EXPECT_THAT(
      runner_.argvs,
      ElementsAre(
          Argv{"env", "-C", source_.string(), "cmake", "--preset",
               "fedora-tests"},
          Argv{"cmake", "--build", tests, "-j", "3"},
          Argv{"ctest", "--test-dir", tests, "-j", "3", "--no-tests=error"},
          Argv{"env", "-C", source_.string(), "cmake", "--preset", "fedora"},
          Argv{"cmake", "--build", build, "-j", "3"},
          Argv{"cmake", "--install", build}));
  EXPECT_EQ(read_file(self_), "new");
}

TEST_F(SelfBuildTest, FailedTestsInstallNothing) {
  configured("build-termux-tests");
  configured("build-termux");
  runner_.fail_on = "ctest";
  EXPECT_EQ(run(SelfTests::kFirst), 2);
  EXPECT_THAT(runner_.ran, ElementsAre("build", "test"));
  EXPECT_TRUE(read_file(log_).ends_with("== exit 2\n"));
  EXPECT_EQ(read_file(self_), "old");
}

TEST_F(SelfBuildTest, EachFolderIsConfiguredOnlyWithoutItsCache) {
  configured("build-termux-tests");
  EXPECT_EQ(run(SelfTests::kFirst), 0);
  EXPECT_THAT(runner_.ran,
              ElementsAre("build", "test", "configure", "build", "install"));
}

TEST_F(SelfBuildTest, AFailedBuildStopsTheChain) {
  configured("build-termux");
  runner_.fail_on = "--build";
  EXPECT_EQ(run(SelfTests::kSkip), 2);
  // A cache: no configure; nothing after the build.
  EXPECT_THAT(runner_.ran, ElementsAre("build"));
  EXPECT_TRUE(read_file(log_).ends_with("== exit 2\n"));
  EXPECT_EQ(read_file(self_), "old");
}

TEST_F(SelfBuildTest, AFailedInstallPutsTheRunningBinaryBack) {
  configured("build-termux");
  runner_.fail_on = "--install";
  EXPECT_EQ(run(SelfTests::kSkip), 2);
  EXPECT_THAT(runner_.ran, ElementsAre("build", "install"));
  EXPECT_EQ(read_file(self_), "old");
  EXPECT_FALSE(fs::exists(self_.string() + ".old"));
}

TEST_F(SelfBuildTest, AnInstallElsewhereLeavesTheRunningBinary) {
  configured("build-termux");
  runner_.installs_to = root_ / "elsewhere" / "maestro";
  EXPECT_EQ(run(SelfTests::kSkip), 0);
  EXPECT_EQ(read_file(self_), "old");
  EXPECT_THAT(out_.str(), HasSubstr("the install didn't write"));
}

// The proot's maestro builds itself with the fedora preset, in its own
// build folder, its commands run in the container as they are: not through
// native, whose Termux has no Fedora clang (2026-12-06: "faz a build do
// proot fedora").
TEST_F(SelfBuildTest, TheProotsMaestroBuildsTheFedoraPresetInTheContainer) {
  runner_.installs_to = self_;
  EXPECT_EQ(run(SelfTests::kSkip, SelfBuild::kFedora), 0);
  const std::string build = (source_ / "build-fedora").string();
  EXPECT_THAT(runner_.argvs,
              ElementsAre(Argv{"env", "-C", source_.string(), "cmake",
                               "--preset", "fedora"},
                          Argv{"cmake", "--build", build, "-j", "3"},
                          Argv{"cmake", "--install", build}));
  EXPECT_EQ(read_file(self_), "new");
}

TEST_F(SelfBuildTest, EachPresetHasItsOwnBuildFolders) {
  // build-termux's caches are not build-fedora's: still configured.
  configured("build-termux-tests");
  configured("build-termux");
  EXPECT_EQ(run(SelfTests::kFirst, SelfBuild::kFedora), 0);
  EXPECT_THAT(runner_.ran, ElementsAre("configure", "build", "test",
                                       "configure", "build", "install"));
  EXPECT_NE(SelfBuild::kTermux, SelfBuild::kFedora);
  EXPECT_NE(SelfBuild::kTermux.tests_dir, SelfBuild::kTermux.build_dir);
  EXPECT_NE(SelfBuild::kFedora.tests_dir, SelfBuild::kFedora.build_dir);
  EXPECT_EQ(SelfBuild::kTermux.shell, maestro::SelfShell::kTermux);
  EXPECT_EQ(SelfBuild::kFedora.shell, maestro::SelfShell::kHere);
  EXPECT_EQ(SelfBuild::kProotFedora.shell, maestro::SelfShell::kProot);
  EXPECT_EQ(SelfBuild::kProotFedora.build_dir, SelfBuild::kFedora.build_dir);
}

TEST_F(SelfBuildTest, TheBuildFoldersOwnBinaryIsNeverMoved) {
  self_ = source_ / "build-termux" / "maestro";
  write_file(self_, "built");
  EXPECT_EQ(run(SelfTests::kSkip), 0);
  EXPECT_EQ(read_file(self_), "built");
  EXPECT_FALSE(fs::exists(self_.string() + ".old"));
}

// `maestro self proot-fedora` (the user, 2026-12-10: "Faz o um comando
// maestro self proot-fedora para compilar um executavel aarch no proot"):
// from Termux, the sources in the container's rootfs; each command runs in
// the container through proot-distro login, on the container's paths, and
// the caches are read from Termux's side.
TEST_F(SelfBuildTest, ProotFedoraBuildsInTheContainerThroughProotDistro) {
  const fs::path rootfs = root_ / "usr" / "var" / "lib" / "proot-distro" /
                          "containers" / "fedora" / "rootfs";
  source_ = rootfs / "home" / "joao" / "projects" / "maestro-build";
  fs::create_directories(source_);
  write_file(source_ / "build-fedora-tests" / "CMakeCache.txt", "");
  const fs::path old_self = self_;
  self_.clear();  // Termux's binary stays: another one is installed.
  EXPECT_EQ(run(SelfTests::kFirst, SelfBuild::kProotFedora), 0);
  const std::string inside = "/home/joao/projects/maestro-build";
  const std::string tests = inside + "/build-fedora-tests";
  const std::string build = inside + "/build-fedora";
  const Argv login{
      "env",          "PATH=/data/data/com.termux/files/usr/bin:/system/bin",
      "proot-distro", "login",
      "fedora",       "--user",
      "joao",         "--"};
  const auto in_proot = [&](Argv argv) {
    Argv whole = login;
    whole.insert(whole.end(), argv.begin(), argv.end());
    return whole;
  };
  EXPECT_THAT(runner_.argvs,
              ElementsAre(in_proot({"cmake", "--build", tests, "-j", "3"}),
                          in_proot({"ctest", "--test-dir", tests, "-j", "3",
                                    "--no-tests=error"}),
                          in_proot({"env", "-C", inside, "cmake", "--preset",
                                    "fedora"}),
                          in_proot({"cmake", "--build", build, "-j", "3"}),
                          in_proot({"cmake", "--install", build})));
  EXPECT_EQ(read_file(old_self), "old");
  EXPECT_FALSE(fs::exists(old_self.string() + ".old"));
  EXPECT_EQ(log_.parent_path(), source_ / "logs");
}

TEST_F(SelfBuildTest, ProotFedoraRefusesSourcesOutsideAContainer) {
  EXPECT_EQ(run(SelfTests::kSkip, SelfBuild::kProotFedora), 127);
  EXPECT_TRUE(runner_.argvs.empty());
  EXPECT_THAT(read_file(log_), HasSubstr("in no proot-distro container"));
  EXPECT_TRUE(read_file(log_).ends_with("== exit 127\n"));
}

TEST(ProotPlace, ReadsTheContainerUserAndInsidePath) {
  using maestro::proot_place;
  using maestro::ProotPlace;
  EXPECT_EQ(proot_place("/data/data/com.termux/files/usr/var/lib/proot-distro/"
                        "containers/fedora/rootfs/home/joao/projects/m"),
            (ProotPlace{"fedora", "joao", "/home/joao/projects/m"}));
  EXPECT_EQ(proot_place("/x/proot-distro/containers/debian/rootfs/opt/m"),
            (ProotPlace{"debian", "", "/opt/m"}));
  EXPECT_EQ(proot_place("/home/joao/projects/maestro-build"), std::nullopt);
  EXPECT_EQ(proot_place("/x/containers/fedora/rootfs/home/j"), std::nullopt);
}

}  // namespace

namespace {

// The window's self (selfwindow.h): `maestro self <words> --log <log>`
// started on its own, its lines from where the log ended; Resume the same
// command on the same log. No program runs: start() answers a pid.
class StartRunner : public maestro::Runner {
 public:
  std::vector<std::vector<std::string>> started;

  std::expected<int, std::string> run(
      const std::vector<std::string>&) override {
    return 0;
  }
  std::expected<maestro::Captured, std::string> capture(
      const std::vector<std::string>&) override {
    return maestro::Captured{0, ""};
  }
  std::expected<pid_t, std::string> start(
      const std::vector<std::string>& argv) override {
    started.push_back(argv);
    return 4242;
  }
  void sleep(int) override {}
};

TEST(SelfRunTest, StartsSelfOnTheWindowsLogAndResumesOnIt) {
  const fs::path root =
      fs::temp_directory_path() / std::format("maestro-selfrun-{}", getpid());
  fs::remove_all(root);
  const fs::path log = root / "logs" / "self-1.log";
  StartRunner runner;
  maestro::SelfRun run(runner, "/bin/maestro", {"test", "proot-fedora"});
  const auto first = run.start(log);
  ASSERT_TRUE(first.has_value());
  EXPECT_EQ(first->worker, 4242);
  EXPECT_EQ(first->log, log);
  EXPECT_EQ(first->offset, 0U);
  // The child writes it; Resume's lines start where it ends.
  write_file(log, "== exit 130\n");
  const auto again = run.restart(*first);
  ASSERT_TRUE(again.has_value());
  EXPECT_EQ(again->offset, 12U);
  const std::vector<std::string> command{"/bin/maestro", "self",  "test",
                                         "proot-fedora", "--log", log.string()};
  EXPECT_THAT(runner.started, ElementsAre(command, command));
  fs::remove_all(root);
}

// SelfBuild appends: the window's Resume keeps the paused run's lines.
TEST_F(SelfBuildTest, TheLogIsAppendedTo) {
  configured("build-termux");
  runner_.installs_to = self_;
  SelfBuild build(runner_, kNative, SelfBuild::kTermux, SelfTests::kSkip,
                  source_, self_, out_);
  const fs::path log = source_ / "logs" / "self-x.log";
  write_file(log, "paused\n");
  EXPECT_EQ(build.run(log), 0);
  const std::string logged = read_file(log);
  EXPECT_TRUE(logged.starts_with("paused\n"));
  EXPECT_TRUE(logged.ends_with("== exit 0\n"));
}

}  // namespace
