// SPDX-License-Identifier: BSD-3-Clause

// The battery's check, FreeMemory.py's arguments and run-termux.sh's
// command against a fake Runner (test_buildapk.py's parts of them, in C++).

#include <PCH.h>

#include "devicesteps.h"
#include "process.h"

using maestro::Battery;
using maestro::Captured;
using maestro::FreeMemory;
using maestro::PhoneAccess;
using maestro::Runner;
using maestro::TermuxX11;
using testing::_;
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
const std::string kPath =
    "PATH=/data/data/com.termux/files/usr/bin:/system/bin";

TEST(BatteryTest, HotStopsUnlessForced) {
  StrictMock<FakeRunner> runner;
  const Argv status = {"timeout", "30",  "native",
                       "env",     kPath, "termux-battery-status"};
  EXPECT_CALL(runner, capture(status))
      .WillOnce(Return(Captured{0, R"({"health":"GOOD","temperature":91.5})"}))
      .WillOnce(Return(Captured{0, R"({"temperature":91.5})"}))
      .WillOnce(Return(Captured{0, R"({"temperature":35})"}))
      .WillOnce(Return(Captured{1, "no Termux:API"}));
  std::ostringstream out;
  Battery battery(runner, kContainer, out);
  EXPECT_FALSE(battery.check(false));
  EXPECT_THAT(out.str(), HasSubstr("the phone is at 91.5 °C"));
  EXPECT_TRUE(battery.check(true));
  EXPECT_TRUE(battery.check(false));
  // Without Termux:API, nothing to go by: the build starts.
  EXPECT_TRUE(battery.check(false));
  EXPECT_THAT(out.str(), HasSubstr("termux-battery-status gave 1"));
}

TEST(FreeMemoryTest, BrowsersOnKeepsTheBrowsersAndYoutube) {
  const Argv plain = FreeMemory::command(false);
  ASSERT_EQ(plain.size(), 1U);
  EXPECT_TRUE(plain[0].ends_with("/home/.local/bin/FreeMemory.py"));
  const Argv kept = FreeMemory::command(true);
  for (const char* package :
       {"org.mozilla.firefox", "org.mozilla.fenix", "com.android.chrome",
        "com.google.android.youtube",
        "com.google.android.apps.youtube.music"}) {
    EXPECT_NE(std::ranges::find(kept, package), kept.end()) << package;
  }
  EXPECT_EQ(std::ranges::count(kept, "--keep"), 7);
}

TEST(FreeMemoryTest, AFailureStops) {
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, stream(_, _)).WillOnce(Return(2));
  std::ostringstream out;
  EXPECT_FALSE(FreeMemory(runner, kContainer, out).run(false));
  EXPECT_THAT(out.str(), HasSubstr("FreeMemory.py failed (2)"));
}

TEST(TermuxX11Test, TheProjectsScriptOnTheBuildDir) {
  StrictMock<FakeRunner> runner;
  std::ostringstream out;
  TermuxX11 x11(runner, kContainer, out);
  EXPECT_EQ(x11.command("build/build-termux-max", false),
            (Argv{"native", "env", "MEDIAPLAYER_BUILD=build/build-termux-max",
                  "sh", "run-termux.sh"}));
  EXPECT_EQ(TermuxX11(runner, PhoneAccess{}, out)
                .command("build/build-termux", true)
                .back(),
            "qml-preview.sh");
  EXPECT_CALL(runner, stream(x11.command("build/build-termux", false), _))
      .WillOnce(Return(0))
      .WillOnce(Return(1));
  EXPECT_TRUE(x11.open("build/build-termux", false));
  EXPECT_FALSE(x11.open("build/build-termux", false));
  EXPECT_THAT(out.str(), HasSubstr("run-termux.sh failed"));
}

}  // namespace
