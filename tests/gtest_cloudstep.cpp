// SPDX-License-Identifier: BSD-3-Clause

// --cloud against a scripted Runner: the runs' titles and inputs, a run
// found and watched (each step once, as it ends), its log kept and its APK
// downloaded beside the commit's VERSION, and a failed run (cloud.py's
// tests, in C++).

#include <PCH.h>

#include "cloudstep.h"
#include "process.h"
#include "target.h"

using maestro::Captured;
using maestro::cloud_target;
using maestro::CloudBuildRun;
using maestro::CloudStep;
using maestro::Runner;
using maestro::Target;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;

namespace {

namespace fs = std::filesystem;
using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

std::string joined(const Argv& argv) {
  std::string line;
  for (const std::string& word : argv) line += (line.empty() ? "" : " ") + word;
  return line;
}

// Answers by the command's words (without `timeout N`): what it isn't told
// succeeds quietly. stream() says its lines.
class ScriptedRunner : public Runner {
 public:
  std::map<std::string, Captured> answers;
  std::map<std::string, std::pair<std::vector<std::string>, int>> streams;
  std::function<void(const Argv&)> on_capture;
  std::vector<std::string> ran;

  std::expected<int, std::string> run(const Argv&) override { return 0; }
  std::expected<Captured, std::string> capture(const Argv& argv) override {
    const Argv words =
        argv.front() == "timeout" ? Argv(argv.begin() + 2, argv.end()) : argv;
    ran.push_back(joined(words));
    if (on_capture) on_capture(words);
    const auto found = answers.find(joined(words));
    return found == answers.end() ? Captured{0, ""} : found->second;
  }
  std::expected<int, std::string> stream(const Argv& argv,
                                         const OnLine& on_line) override {
    ran.push_back(joined(argv));
    const auto& [lines, code] = streams[joined(argv)];
    for (const std::string& line : lines) on_line(line);
    return code;
  }
  void sleep(int) override {}
};

// gh run watch's frames: the whole table at every refresh.
std::vector<std::string> frames(int failed_at) {
  std::vector<std::string> lines;
  const std::vector<std::string> steps = {"Set up job", "Build", "Upload"};
  for (const int done : {0, 1, 1, 2}) {
    for (const char* head :
         {"Refreshing run status every 15 seconds.\n", "\n",
          "* main Build APK · 1\n", "Triggered via push now\n", "JOBS\n",
          "* apk (ID 9)\n"}) {
      lines.emplace_back(head);
    }
    for (int i = 0; i < 3; ++i) {
      const char* mark = i < done && i != failed_at   ? "✓"
                         : i == failed_at && done > i ? "X"
                                                      : "*";
      lines.push_back(std::format("  {} {}\n", mark, steps[i]));
    }
  }
  return lines;
}

TEST(CloudNamesTest, TitlesInputsAndLabels) {
  const Target app = *cloud_target("android-ci-max", "release");
  const Target debug = *cloud_target("android-ci-debug", "debug");
  const Target maxxxl = *cloud_target("android-ci-maxxxl", "maxxxl");
  // Termux:X11 in the cloud went with termux-docker (2026-12-06).
  EXPECT_FALSE(cloud_target("termux-max", "max").has_value());
  EXPECT_FALSE(cloud_target("android-ci-max", "nope").has_value());
  EXPECT_EQ(CloudStep::run_title(app), std::nullopt);
  EXPECT_EQ(CloudStep::run_title(debug), "Build APK (debug)");
  EXPECT_TRUE(CloudStep::dispatch_inputs(app).empty());
  EXPECT_THAT(CloudStep::dispatch_inputs(debug),
              ElementsAre("-f", "variant=debug"));
  EXPECT_EQ(CloudStep::label(app), "cloud");
  EXPECT_EQ(CloudStep::label(debug), "cloud (debug)");
  EXPECT_EQ(CloudStep::workflow(debug), "build-apk.yml");
  EXPECT_EQ(CloudStep::artifact(app), "MediaPlayerApp-unsigned");
  EXPECT_EQ(CloudStep::artifact(debug), "MediaPlayerApp-debug");
  // -gz: build-apk.yml's variant maxxxl (OwlView 0.0.78), the app's own
  // package, under an artifact of its own.
  EXPECT_EQ(CloudStep::run_title(maxxxl), "Build APK (maxxxl)");
  EXPECT_THAT(CloudStep::dispatch_inputs(maxxxl),
              ElementsAre("-f", "variant=maxxxl"));
  EXPECT_EQ(CloudStep::label(maxxxl), "cloud (maxxxl)");
  EXPECT_EQ(CloudStep::artifact(maxxxl), "MediaPlayerApp-maxxxl");
  EXPECT_FALSE(maxxxl.debuggable);
  // The app's runs are every one but the other variants': a maxxxl run is
  // no release run either.
  const std::vector<CloudBuildRun> runs = {
      {1, "completed", "success", "fix: x"},
      {2, "completed", "success", "Build APK (debug)"},
      {3, "in_progress", std::nullopt, "Build APK (relDbg)"},
      {4, "completed", "success", "Build APK (maxxxl)"}};
  EXPECT_EQ(CloudStep::runs_of(app, runs).size(), 1U);
  EXPECT_EQ(CloudStep::runs_of(debug, runs).front().databaseId, 2);
  EXPECT_EQ(CloudStep::runs_of(maxxxl, runs).front().databaseId, 4);
}

class CloudStepTest : public testing::Test {
 protected:
  CloudStepTest()
      : root_(fs::temp_directory_path() /
              ("maestro-cloud-" + std::to_string(getpid()))) {
    fs::remove_all(root_);
    fs::create_directories(root_);
    runner_.answers["sh -c command -v gh"] = {0, "/usr/bin/gh\n"};
    runner_.answers["git rev-parse origin/main"] = {0, "abcdef1234\n"};
    runner_.answers["git rev-parse HEAD"] = {0, "abcdef1234\n"};
    runner_.answers["git show abcdef1234:VERSION"] = {0, "0.0.42\n"};
    runner_.answers
        ["gh run list --workflow build-apk.yml --commit abcdef1234 --limit 10 "
         "--json databaseId,status,conclusion,displayTitle"] = {
        0, R"([{"databaseId": 7, "status": "in_progress", "conclusion": "",)"
           R"( "displayTitle": "fix: x"}])"};
    runner_.answers["gh run view 7 --log"] = {0, "a\nb\n"};
    // The download makes the APK where unsigned_apk() looks.
    runner_.on_capture = [this](const Argv& argv) {
      if (argv.size() > 2 && argv[1] == "run" && argv[2] == "download") {
        const fs::path dir = argv.back();
        fs::create_directories(dir);
        std::ofstream(dir / "android-build-release-unsigned.apk")
            << std::string(1'500'000, 'x');
      }
    };
  }
  ~CloudStepTest() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }

  fs::path root_;
  ScriptedRunner runner_;
  std::ostringstream out_;
};

TEST_F(CloudStepTest, ARunWatchedLoggedAndDownloaded) {
  runner_.streams["gh run watch 7 --exit-status --interval 15"] = {frames(-1),
                                                                   0};
  const Target app = *cloud_target("android-ci-max", "release");
  ASSERT_TRUE(CloudStep(runner_, root_, out_).build({app}));
  const std::string text = out_.str();
  // Each step once, as it ends; the table's chatter once at most.
  EXPECT_EQ(std::ranges::count(runner_.ran,
                               "gh workflow run build-apk.yml "
                               "--ref main"),
            0);
  for (const char* step : {"✓ Set up job", "✓ Build"}) {
    const auto first = text.find(step);
    ASSERT_NE(first, std::string::npos) << step;
    EXPECT_EQ(text.find(step, first + 1), std::string::npos) << step;
  }
  EXPECT_THAT(text, Not(HasSubstr("Refreshing run status")));
  EXPECT_THAT(text, HasSubstr("run 7 (in_progress)"));
  EXPECT_THAT(text, HasSubstr("logs/cloud-7.log (2 lines)"));
  EXPECT_THAT(text, HasSubstr("(1.5 MB, unsigned)"));
  EXPECT_TRUE(fs::exists(root_ / "logs/cloud-7.log"));
  std::ifstream version(root_ / "build/build-cloud/VERSION");
  std::string line;
  std::getline(version, line);
  EXPECT_EQ(line, "0.0.42");
}

TEST_F(CloudStepTest, AFailedRunShowsItsFailedSteps) {
  runner_.streams["gh run watch 7 --exit-status --interval 15"] = {frames(1),
                                                                   1};
  runner_.answers["gh run view 7 --log-failed"] = {0, "apk\tBuild\terror: x\n"};
  const Target app = *cloud_target("android-ci-max", "release");
  EXPECT_FALSE(CloudStep(runner_, root_, out_).build({app}));
  EXPECT_THAT(out_.str(), HasSubstr("X Build"));
  EXPECT_THAT(out_.str(), HasSubstr("  apk\tBuild\terror: x"));
  EXPECT_THAT(out_.str(), HasSubstr("the cloud build failed"));
  EXPECT_THAT(runner_.ran, Not(testing::Contains(HasSubstr("download"))));
}

TEST_F(CloudStepTest, WithoutGhNothingStarts) {
  runner_.answers["sh -c command -v gh"] = {1, ""};
  EXPECT_FALSE(CloudStep(runner_, root_, out_)
                   .build({*cloud_target("android-ci-max", "release")}));
  EXPECT_THAT(out_.str(), HasSubstr("--cloud needs gh"));
}

}  // namespace
