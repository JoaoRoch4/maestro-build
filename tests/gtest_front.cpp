// SPDX-License-Identifier: BSD-3-Clause

// The front against a fake Runner (front.py's tests, in C++): what it does
// before the worker, how it starts the worker, and the run's log.

#include <PCH.h>

#include "buildwindow.h"
#include "front.h"
#include "options.h"
#include "process.h"
#include "target.h"

using maestro::Captured;
using maestro::Front;
using maestro::Options;
using maestro::PhoneAccess;
using maestro::Runner;
using testing::_;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Return;
using testing::StrictMock;

namespace {

using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

class FakeRunner : public Runner {
 public:
  MOCK_METHOD((std::expected<pid_t, std::string>), start, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD((std::expected<int, std::string>), stream,
              (const Argv& argv, const OnLine& on_line), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
  MOCK_METHOD(std::optional<int>, exited, (pid_t pid), (override));
};

const PhoneAccess kContainer{false, true};
const PhoneAccess kTermux{false, false};

Front front_for(
    Runner& runner, Argv args, PhoneAccess access = kContainer,
    maestro::Runs::CmdlineOf cmdline_of = &maestro::Runs::proc_cmdline) {
  auto options = maestro::parse_args(args);
  EXPECT_TRUE(options.has_value());
  EXPECT_FALSE(maestro::check(*options, false).has_value());
  return Front(runner, *options, maestro::targets_for(*options, false),
               "/bin/maestro", access, "Termux", cmdline_of);
}

// Every pid reads as a worker's (`maestro step worker … --native-rerun`), or
// as nobody's.
std::string a_worker(pid_t /*pid*/) {
  using namespace std::string_literals;
  return "maestro\0step\0worker\0--native-rerun\0"s;
}
std::string nobody(pid_t /*pid*/) { return {}; }

// A test inside a fresh folder of its own, as the project the run starts in.
class FrontStartTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ = std::filesystem::temp_directory_path() /
            std::format(
                "maestro-front-{}-{}", ::getpid(),
                testing::UnitTest::GetInstance()->current_test_info()->name());
    std::filesystem::remove_all(root_);
    std::filesystem::create_directories(root_ / "logs");
    before_ = std::filesystem::current_path();
    std::filesystem::current_path(root_);
  }
  void TearDown() override {
    std::filesystem::current_path(before_);
    std::filesystem::remove_all(root_);
  }
  // The run left in the background: its log and its worker's pid.
  static void left_running() {
    std::ofstream("logs/buildApk-pc-android-debug-1.log") << "log: …\n";
    std::ofstream("logs/buildApk-pc-android-debug-1.pid") << "4242\n";
  }
  static std::size_t logs() {
    return static_cast<std::size_t>(
        std::ranges::distance(std::filesystem::directory_iterator("logs")));
  }

  std::filesystem::path root_;
  std::filesystem::path before_;
};

}  // namespace

TEST(FrontTest, AdbIsConnectedHereBeforeTheWorker) {
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, run(Argv{"/bin/maestro", "step", "install", "android-max",
                               "--connect-only", "--port", "5555"}))
      .WillOnce(Return(0));
  Front front = front_for(runner, {"-x", "-P", "5555"});
  std::ostringstream out;
  EXPECT_TRUE(front.prepare(out).has_value());
  EXPECT_TRUE(front.connected());
}

TEST(FrontTest, NoAdbIsNoFailure) {
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, run(_)).WillOnce(Return(1));
  Front front = front_for(runner, {});
  std::ostringstream out;
  EXPECT_TRUE(front.prepare(out).has_value());
  EXPECT_FALSE(front.connected());
}

TEST(FrontTest, PyrightComesFirstTheCloudIsTheWorkers) {
  StrictMock<FakeRunner> runner;
  testing::InSequence order;
  EXPECT_CALL(runner, stream(Argv{"/bin/maestro", "step", "pyright"}, _))
      .WillOnce([](const Argv&, const OnLine& on_line) {
        on_line("0 errors");
        return 0;
      });
  Front checked = front_for(runner, {"-kn"});
  std::ostringstream out;
  EXPECT_TRUE(checked.prepare(out).has_value());
  EXPECT_EQ(out.str(), "0 errors\n");

  // The cloud runs in the worker, inside the build's window: the front
  // only connects adb (no `step cloud` here; the StrictMock refuses one).
  EXPECT_CALL(runner, run(_)).WillOnce(Return(0));
  Front cloud = front_for(runner, {"-Ag"});
  EXPECT_TRUE(cloud.prepare(out).has_value());
}

TEST(FrontTest, TermuxNeedsNoAdb) {
  StrictMock<FakeRunner> runner;
  Front front = front_for(runner, {"-t"});
  std::ostringstream out;
  EXPECT_TRUE(front.prepare(out).has_value());
}

TEST(FrontTest, TheWorkerRunsNativelyWithTheRunsLog) {
  StrictMock<FakeRunner> runner;
  EXPECT_THAT(front_for(runner, {"-xT", "-j", "2"})
                  .worker_command("logs/buildApk-android-max-1.log"),
              ElementsAre("native", "/bin/maestro", "step", "worker",
                          "--max-optimization", "--jobs", "2", "--native-rerun",
                          "--run-log", "logs/buildApk-android-max-1.log"));
  EXPECT_THAT(front_for(runner, {"-t"}, kTermux).worker_command("a.log"),
              ElementsAre("/bin/maestro", "step", "worker", "--termux",
                          "--native-rerun", "--run-log", "a.log"));
}

TEST(FrontTest, TheRunsLog) {
  StrictMock<FakeRunner> runner;
  EXPECT_EQ(front_for(runner, {"-L", "mine.log"}).log_path(0),
            std::filesystem::path("mine.log"));
  const std::string named =
      front_for(runner, {"-D"}).log_path(std::time(nullptr)).string();
  EXPECT_TRUE(named.starts_with("logs/buildApk-android-debug-")) << named;
  EXPECT_TRUE(named.ends_with(".log")) << named;
}

// The bug (the user, 2026-12-20: "Testa o bug dele mandar a build atual pra
// bkg e começar uma nova"): Background, then `maestro B` started a second
// worker beside the first. Now the start waits, before any log or worker.
TEST_F(FrontStartTest, ARunInTheBackgroundMakesTheNextOneWait) {
  StrictMock<FakeRunner> runner;  // no adb, no worker: none may start
  left_running();
  Front front = front_for(runner, {"-D"}, kTermux, &a_worker);
  std::ostringstream out;
  const auto started = front.start(out);
  ASSERT_FALSE(started.has_value());
  EXPECT_EQ(started.error(), 2);
  EXPECT_THAT(out.str(), HasSubstr("a build still goes"));
  EXPECT_THAT(out.str(), HasSubstr("buildApk-pc-android-debug-1.log"));
  EXPECT_EQ(logs(), 2U);  // the old run's files only
}

// A .pid whose worker is gone (or whose pid another program took since)
// doesn't hold the next run.
TEST_F(FrontStartTest, AGoneWorkersPidDoesNotWait) {
  StrictMock<FakeRunner> runner;
  left_running();
  // prepare() may try adb first; none here is no failure.
  EXPECT_CALL(runner, run(_)).WillRepeatedly(Return(1));
  EXPECT_CALL(runner, start(_)).WillOnce(Return(pid_t{777}));
  Front front = front_for(runner, {"-D"}, kTermux, &nobody);
  std::ostringstream out;
  const auto started = front.start(out);
  ASSERT_TRUE(started.has_value()) << out.str();
  EXPECT_EQ(started->worker, 777);
  EXPECT_EQ(logs(), 3U);  // and the new run's log
}

// The worker a new `maestro` opens again (the user, 2026-12-20: "ele tinha que
// abrir o que já está aberto e retomar a compilação que já estava indo"):
// not this process's child, so its end is seen in /proc and its code read
// from its log; a Resume's worker is a child, reaped by the runner.
namespace {

bool g_adopted_alive = true;
std::string adopted_cmdline(pid_t pid) {
  if (pid == 4242 && g_adopted_alive) return a_worker(pid);
  return {};
}

}  // namespace

TEST_F(FrontStartTest, AnAdoptedWorkersEndIsReadFromItsLog) {
  StrictMock<FakeRunner> runner;
  Front front = front_for(runner, {"-D"}, kTermux, &nobody);
  struct Case {
    std::string_view last;
    int code;
  };
  static constexpr auto kCases = std::to_array<Case>({
      {"\nDone in 4 min (10:00 → 10:04; this worker 240 s; clock ok).\n", 0},
      {"\nmaestro: interrupted\n", 130},
      {"\nmaestro: gradle failed\n", 1},
  });
  for (const Case& it : kCases) {
    const std::filesystem::path log = "logs/buildApk-android-debug-9.log";
    std::ofstream(log) << "==> cmake\n";
    maestro::AdoptedRun run(front, 4242, log, &adopted_cmdline);
    g_adopted_alive = true;
    EXPECT_FALSE(run.exited(4242).has_value()) << it.last;
    std::ofstream(log, std::ios::app) << it.last;
    g_adopted_alive = false;
    EXPECT_EQ(run.exited(4242), std::optional(it.code)) << it.last;
  }
}

TEST_F(FrontStartTest, AResumedWorkerOfAnAdoptedRunIsTheRunnersChild) {
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, exited(pid_t{777}))
      .WillOnce(Return(std::nullopt))
      .WillOnce(Return(std::optional(0)));
  Front front = front_for(runner, {"-D"}, kTermux, &nobody);
  maestro::AdoptedRun run(front, 4242, "logs/none.log", &adopted_cmdline);
  EXPECT_FALSE(run.exited(777).has_value());
  EXPECT_EQ(run.exited(777), std::optional(0));
}
