// SPDX-License-Identifier: BSD-3-Clause

// The worker's steps in order against a recording Runner (worker.py's
// tests, in C++): what each line of options runs, the boost undone after a
// failure or a stop, and the steps' environment.

#include <PCH.h>

#include "options.h"
#include "process.h"
#include "target.h"
#include "worker.h"

using maestro::Captured;
using maestro::CheckWants;
using maestro::Options;
using maestro::Runner;
using maestro::Worker;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Pair;

namespace {

using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

// Every `maestro step …` the worker streams, as one line each; a step
// named in failing ends with 1.
class Recorder : public Runner {
 public:
  std::expected<int, std::string> run(const Argv& argv) override {
    return stream(argv, [](std::string_view) {});
  }
  std::expected<Captured, std::string> capture(const Argv& argv) override {
    (void)stream(argv, [](std::string_view) {});
    return Captured{};
  }
  std::expected<int, std::string> stream(const Argv& argv,
                                         const OnLine& on_line) override {
    std::string line;
    // Without the program and "step".
    for (std::size_t i = 2; i < argv.size(); ++i) {
      line += (line.empty() ? "" : " ") + argv[i];
    }
    calls.push_back(line);
    on_line("did " + line);
    if (on_step) on_step(line);
    return failing.contains(argv.size() > 2 ? argv[2] : "") ? 1 : 0;
  }
  void sleep(int /*seconds*/) override {}

  std::vector<std::string> calls;
  std::set<std::string, std::less<>> failing;
  std::function<void(const std::string&)> on_step;
};

Options parsed(Argv args) {
  auto options = maestro::parse_args(args);
  EXPECT_TRUE(options.has_value());
  EXPECT_FALSE(maestro::check(*options, false).has_value());
  return *options;
}

// The steps a line of options runs on the phone, the daemons' stop after.
std::vector<std::string> steps_of(const Argv& args, Recorder& runner,
                                  std::ostream& out) {
  const Options options = parsed(args);
  Worker worker(runner, options, maestro::targets_for(options, false),
                "/bin/maestro", false, out);
  (void)worker.steps();
  return runner.calls;
}

}  // namespace

TEST(WorkerTest, ABuildBoostsBuildsUnboostsThenInstalls) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(steps_of({"-x"}, runner, out),
              ElementsAre("battery", "boost", "sounds", "target android-max",
                          "unboost", "sign android-max",
                          "install android-max --no-prompt --open"));
  // Each step's lines go to the log.
  EXPECT_THAT(out.str(), HasSubstr("did target android-max\n"));
}

TEST(WorkerTest, TheOptionsReachTheirSteps) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(steps_of({"-cvfMwnj2", "-P", "5555"}, runner, out),
              ElementsAre("battery --force", "free-memory --browsers-on",
                          "boost --browsers-on", "sounds",
                          "target android --clean --jobs 2 --verbose",
                          "unboost", "sign android"));
}

TEST(WorkerTest, ThePortGoesToTheInstall) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(steps_of({"-br", "-P", "5555"}, runner, out),
              ElementsAre("battery", "sounds", "target android", "sign android",
                          "install android --port 5555 --no-prompt"));
}

TEST(WorkerTest, AllBuildsEveryOneThenChecksThenInstallsInsideTheBoost) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(
      steps_of({"-AC"}, runner, out),
      ElementsAre("battery", "boost", "sounds", "target android-max",
                  "target android-debug", "target android-relwithdebinfo",
                  "gradle-stop android-max", "lint android-max --check --qml",
                  "lint android-debug --check --qml",
                  "lint android-relwithdebinfo --check --qml",
                  "sign android-max", "install android-max --no-prompt",
                  "sign android-debug", "install android-debug --no-prompt",
                  "sign android-relwithdebinfo",
                  "install android-relwithdebinfo --no-prompt", "unboost"));
}

// -xXD: one build per letter, all inside the boost, then each signed and
// installed, none opened (the user, 2026-12-06: "xXD funcionar com o
// maestro fazendo uma fila de builds em vez de recusar", "em build em fila
// nao abre").
TEST(WorkerTest, AQueueBuildsEachAndOpensNone) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(
      steps_of({"-xXD"}, runner, out),
      ElementsAre("battery", "boost", "sounds", "target android-max",
                  "target android-debug", "target android-relwithdebinfo",
                  "unboost", "sign android-max",
                  "install android-max --no-prompt", "sign android-debug",
                  "install android-debug --no-prompt",
                  "sign android-relwithdebinfo",
                  "install android-relwithdebinfo --no-prompt"));
  // Termux:X11's queue: built, none opened on X11.
  Recorder termux;
  EXPECT_THAT(steps_of({"-txDb"}, termux, out),
              ElementsAre("battery", "sounds", "target termux-max",
                          "target termux-debug"));
}

TEST(WorkerTest, CheckOnlyChecksBoostedAndNothingElse) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(
      steps_of({"-kNa", "-o", "ytdlp", "-j", "2"}, runner, out),
      ElementsAre("battery", "boost",
                  "lint android --ast --only ytdlp --only-checks --jobs 2",
                  "unboost"));
}

TEST(WorkerTest, TermuxOpensOnX11) {
  Recorder runner;
  std::ostringstream out;
  EXPECT_THAT(steps_of({"-p", "-b"}, runner, out),
              ElementsAre("battery", "sounds", "target termux-preview",
                          "x11 termux-preview --preview"));
}

TEST(WorkerTest, AFailedBuildStillUndoesTheBoost) {
  Recorder runner;
  runner.failing.insert("target");
  std::ostringstream out;
  const Options options = parsed({"-x"});
  Worker worker(runner, options, maestro::targets_for(options, false),
                "/bin/maestro", false, out);
  const auto done = worker.steps();
  ASSERT_FALSE(done.has_value());
  EXPECT_FALSE(done.error().interrupted);
  EXPECT_EQ(done.error().message,
            "maestro step target android-max failed (see above)");
  EXPECT_THAT(runner.calls, ElementsAre("battery", "boost", "sounds",
                                        "target android-max", "unboost"));
}

TEST(WorkerTest, AStopEndsTheStepsAndStillUndoesTheBoost) {
  Recorder runner;
  bool stopped = false;
  runner.on_step = [&stopped](const std::string& line) {
    if (line.starts_with("target")) stopped = true;
  };
  std::ostringstream out;
  const Options options = parsed({"-A"});
  Worker worker(runner, options, maestro::targets_for(options, false),
                "/bin/maestro", false, out, [&stopped] { return stopped; });
  const auto done = worker.steps();
  ASSERT_FALSE(done.has_value());
  EXPECT_TRUE(done.error().interrupted);
  EXPECT_THAT(runner.calls, ElementsAre("battery", "boost", "sounds",
                                        "target android-max", "unboost"));
  // The daemons stop even after a stop.
  worker.stop_daemons();
  EXPECT_EQ(runner.calls.back(), "gradle-stop android-max");
}

TEST(WorkerTest, OnThePcNoBatteryNorBoost) {
  Recorder runner;
  std::ostringstream out;
  const Options options = parsed({"-n"});
  Worker worker(runner, options, maestro::targets_for(options, true),
                "/bin/maestro", true, out);
  ASSERT_TRUE(worker.steps().has_value());
  EXPECT_THAT(runner.calls,
              ElementsAre("sounds", "target pc-android", "sign pc-android"));
}

// The sounds first: one that fails stops the run before anything is built
// (the user, 2026-12-23: "faz o maestro B chamar o maestro sounds").
TEST(WorkerTest, ASoundThatFailsStopsTheBuild) {
  Recorder runner;
  runner.failing.insert("sounds");
  std::ostringstream out;
  EXPECT_THAT(steps_of({"-x"}, runner, out),
              ElementsAre("battery", "boost", "sounds", "unboost"));
}

TEST(WorkerTest, TheCloudsBuildMustBeThere) {
  // The cloud is the worker's first step, so the build's window shows it
  // from the start (the user, 2026-12-18: "quando o programa abre no
  // terminal e não mostra a interface, quando ... você inicia a compilação
  // na nuvem"); what it downloaded must then be there.
  Recorder runner;
  std::ostringstream out;
  const Options options = parsed({"-g"});
  Worker worker(runner, options, maestro::targets_for(options, false),
                "/bin/maestro", false, out);
  const auto done = worker.steps();
  ASSERT_FALSE(done.has_value());
  EXPECT_THAT(done.error().message, HasSubstr("no cloud build"));
  EXPECT_THAT(runner.calls, ElementsAre("cloud android-ci-max:release"));
  EXPECT_THAT(out.str(), HasSubstr("did cloud android-ci-max:release"));
}

TEST(WorkerTest, AFailedCloudStepInstallsNothing) {
  Recorder runner;
  runner.failing.insert("cloud");
  std::ostringstream out;
  const Options options = parsed({"-Ag"});
  Worker worker(runner, options, maestro::targets_for(options, false),
                "/bin/maestro", false, out);
  const auto done = worker.steps();
  ASSERT_FALSE(done.has_value());
  EXPECT_THAT(done.error().message, HasSubstr("maestro step cloud"));
  // Every target's run, found or started, in one step; then nothing.
  EXPECT_THAT(runner.calls, ElementsAre("cloud android-ci-max:release "
                                        "android-ci-debug:debug "
                                        "android-ci-relwithdebinfo:relDbg"));
}

TEST(WorkerTest, TheChecksAskedByTheOptions) {
  EXPECT_EQ(
      CheckWants::of(parsed({"-C"})),
      (CheckWants{.on = true, .outputs = {}, .qml = true, .python = true}));
  EXPECT_EQ(CheckWants::of(parsed({"-kN", "-s", "-a", "-o", "x.qml"})),
            (CheckWants{.on = false,
                        .outputs = {"ast", "asm"},
                        .qml = true,
                        .python = false}));
  EXPECT_EQ(
      CheckWants::of(parsed({"-k", "-o", "ytdlp"})),
      (CheckWants{.on = true, .outputs = {}, .qml = false, .python = false}));
}

TEST(WorkerTest, TheStepsEnvironment) {
  EXPECT_THAT(
      Worker::environment("", "/usr/bin", false, true, false),
      ElementsAre(Pair("GRADLE_OPTS", "-Dorg.gradle.logging.level=info")));
  const auto phone =
      Worker::environment("-Xmx1g", "/usr/bin", true, false, true);
  ASSERT_EQ(phone.size(), 4U);
  EXPECT_EQ(phone[0].second,
            "-Xmx1g -Dorg.gradle.logging.level=info "
            "-Dorg.gradle.warning.mode=all "
            "-Dorg.gradle.logging.stacktrace=all");
  EXPECT_THAT(phone[1], Pair("JAVA_HOME", Worker::jdk().string()));
  EXPECT_EQ(phone[2].first, "PATH");
  EXPECT_TRUE(phone[2].second.starts_with(Worker::jdk().string() + "/bin:"));
  EXPECT_TRUE(phone[2].second.ends_with("/files/usr/bin:/system/bin:/usr/bin"));
  EXPECT_THAT(phone[3], Pair("RISH_APPLICATION_ID", "com.termux"));
}
