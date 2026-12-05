// SPDX-License-Identifier: BSD-3-Clause

// The front against a fake Runner (front.py's tests, in C++): what it does
// before the worker, how it starts the worker, and the run's log.

#include <PCH.h>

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
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD((std::expected<int, std::string>), stream,
              (const Argv& argv, const OnLine& on_line), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

const PhoneAccess kContainer{false, true};
const PhoneAccess kTermux{false, false};

Front front_for(Runner& runner, Argv args, PhoneAccess access = kContainer) {
  auto options = maestro::parse_args(args);
  EXPECT_TRUE(options.has_value());
  EXPECT_FALSE(maestro::check(*options, false).has_value());
  return Front(runner, *options, maestro::targets_for(*options, false),
               "/bin/maestro", access, "Termux");
}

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

TEST(FrontTest, PyrightAndTheCloudComeFirst) {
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

  EXPECT_CALL(
      runner,
      stream(Argv{"/bin/maestro", "step", "cloud", "android-ci-max:release",
                  "android-ci-debug:debug", "android-ci-relwithdebinfo:relDbg"},
             _))
      .WillOnce(Return(1));
  Front cloud = front_for(runner, {"-Ag"});
  const auto prepared = cloud.prepare(out);
  ASSERT_FALSE(prepared.has_value());
  EXPECT_THAT(prepared.error(), HasSubstr("maestro step cloud"));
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
