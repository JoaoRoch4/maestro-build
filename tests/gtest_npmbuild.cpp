// SPDX-License-Identifier: BSD-3-Clause

// The build of a TypeScript project (npmbuild.h; the user, 2026-12-22: "Faz
// o maestro compilar o ts do ibh", then "build, check e deploy"): its npm
// scripts build, check and deploy in that order, each only after the one
// before it passed and only when the package.json has it, run where maestro
// runs (Termux's PATH natively, never through native: the node_modules has
// TypeScript 7's binary for one side), and the log ending with its exit.
// No program runs: the runner answers.

#include <PCH.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "npmbuild.h"
#include "options.h"
#include "phone.h"
#include "selfwindow.h"

namespace {

namespace fs = std::filesystem;

using maestro::Captured;
using maestro::NpmBuild;
using maestro::PhoneAccess;
using testing::ElementsAre;
using testing::HasSubstr;

std::string read_file(const fs::path& file) {
  std::ifstream in(file);
  return {std::istreambuf_iterator<char>(in), {}};
}

// Records each command, says a line for it and answers 0, except the
// script named fail_on.
class NpmRunner : public maestro::Runner {
 public:
  std::vector<std::vector<std::string>> argvs;
  std::string fail_on;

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
    on_line(argv.back() + " says hi\n");
    return !fail_on.empty() && argv.back() == fail_on ? 1 : 0;
  }
  void sleep(int) override {}
};

class NpmBuildTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ = fs::temp_directory_path() /
            std::format("maestro-npmbuild-{}", ::getpid());
    fs::remove_all(root_);
    fs::create_directories(root_ / ".git");
  }
  void TearDown() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  void scripts(std::string_view names) {
    std::ofstream(root_ / "package.json")
        << std::format(R"({{"scripts": {{{}}}}})", names);
  }
  // The scripts the runner was asked to run, in order.
  std::vector<std::string> ran() const {
    std::vector<std::string> names;
    for (const auto& argv : runner_.argvs) names.push_back(argv.back());
    return names;
  }

  fs::path root_;
  NpmRunner runner_;
  std::ostringstream out_;
};

TEST_F(NpmBuildTest, BuildThenCheckThenDeploy) {
  scripts(R"("deploy": "d", "check": "c", "build": "b", "smoke": "s")");
  NpmBuild build(runner_, PhoneAccess{true, false}, root_, out_);
  const fs::path log = root_ / "logs" / "npm.log";
  EXPECT_EQ(build.run(log), 0);
  // The project's order, not the file's; smoke isn't a build step.
  EXPECT_THAT(ran(), ElementsAre("build", "check", "deploy"));
  EXPECT_THAT(runner_.argvs[0], ElementsAre("npm", "run", "-s", "build"));
  const std::string text = read_file(log);
  EXPECT_THAT(text, HasSubstr("== npm run -s build\n"));
  EXPECT_THAT(text, HasSubstr("deploy says hi\n"));
  EXPECT_TRUE(text.ends_with("== exit 0\n"));
  EXPECT_EQ(out_.str(), text);
}

TEST_F(NpmBuildTest, AFailedStepStopsTheChain) {
  scripts(R"("build": "b", "check": "c", "deploy": "d")");
  runner_.fail_on = "check";
  NpmBuild build(runner_, PhoneAccess{true, false}, root_, out_);
  const fs::path log = root_ / "logs" / "npm.log";
  EXPECT_EQ(build.run(log), 1);
  // Nothing deployed after a finding.
  EXPECT_THAT(ran(), ElementsAre("build", "check"));
  EXPECT_TRUE(read_file(log).ends_with("== exit 1\n"));
}

TEST_F(NpmBuildTest, OnlyTheScriptsThePackageHas) {
  scripts(R"("build": "b")");
  NpmBuild build(runner_, PhoneAccess{true, false}, root_, out_);
  EXPECT_EQ(build.run(root_ / "logs" / "npm.log"), 0);
  EXPECT_THAT(ran(), ElementsAre("build"));
}

TEST_F(NpmBuildTest, InTermuxWithItsPathNeverThroughNative) {
  scripts(R"("build": "b")");
  // Natively: Termux's PATH.
  NpmBuild native(runner_, PhoneAccess{false, false}, root_, out_);
  EXPECT_EQ(native.run(root_ / "logs" / "a.log"), 0);
  EXPECT_THAT(runner_.argvs.back(), ElementsAre("env", HasSubstr("PATH="),
                                                "npm", "run", "-s", "build"));
  // From the container: there, as is (its node_modules is the container's).
  NpmBuild container(runner_, PhoneAccess{false, true}, root_, out_);
  EXPECT_EQ(container.run(root_ / "logs" / "b.log"), 0);
  EXPECT_THAT(runner_.argvs.back(), ElementsAre("npm", "run", "-s", "build"));
}

TEST_F(NpmBuildTest, TheLogIsTheProjectsWithTheDate) {
  scripts(R"("build": "b")");
  NpmBuild build(runner_, PhoneAccess{true, false}, root_, out_);
  const fs::path log = build.log_path(0);
  EXPECT_EQ(log.parent_path(), root_ / "logs");
  EXPECT_TRUE(log.filename().string().starts_with("npm-"));
  EXPECT_EQ(log.extension(), ".log");
}

TEST_F(NpmBuildTest, NoPackageIsAFailure) {
  NpmBuild build(runner_, PhoneAccess{true, false}, root_, out_);
  const fs::path log = root_ / "logs" / "npm.log";
  EXPECT_EQ(build.run(log), 127);
  EXPECT_TRUE(runner_.argvs.empty());
  EXPECT_THAT(read_file(log), HasSubstr("no build script"));
}

// Its letters are the APK's: only the run's own ones are left (-B, -L).
TEST(NpmLettersTest, OnlyBackgroundAndTheLogFile) {
  const auto refusal = [](std::vector<std::string> args) {
    auto parsed = maestro::parse_args(args);
    EXPECT_TRUE(parsed.has_value());
    return maestro::npm_refusal(*parsed);
  };
  EXPECT_FALSE(refusal({}).has_value());
  EXPECT_FALSE(refusal({"-B"}).has_value());
  EXPECT_FALSE(refusal({"-L", "/tmp/x.log"}).has_value());
  const std::optional<std::string> max = refusal({"-x", "-C"});
  ASSERT_TRUE(max.has_value());
  EXPECT_THAT(*max, HasSubstr("max-optimization"));
  EXPECT_THAT(*max, HasSubstr("check"));
  EXPECT_THAT(*max, HasSubstr("build, check and deploy"));
}

// The window's child: maestro B on the window's log.
TEST(NpmRunTest, TheWindowRunsBOnItsLog) {
  NpmRunner runner;
  const auto run = maestro::SelfRun::build_of(runner, "/bin/maestro");
  EXPECT_THAT(run.command("/p/logs/npm-1.log"),
              ElementsAre("/bin/maestro", "B", "-L", "/p/logs/npm-1.log"));
}

}  // namespace
