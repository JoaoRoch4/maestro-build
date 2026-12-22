// SPDX-License-Identifier: BSD-3-Clause

// --free-memory against a scripted phone shell: what it stops, what it only
// kills in the background, and what it never touches (FreeMemory.py's rules,
// in C++ since 2026-12-22).

#include <PCH.h>

#include "freememory.h"

using maestro::FreeMemory;
using testing::Contains;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;

namespace {

using Set = std::set<std::string>;

// A phone with Firefox, Chrome, a game, mail, a music app that plays, a
// ColorOS app and the system's core running; it keeps what it was asked.
struct FakePhone {
  std::vector<std::string> commands;

  std::string operator()(const std::string& command) {
    commands.push_back(command);
    if (command.starts_with("pm list packages -3")) {
      return "package:org.mozilla.firefox\npackage:com.game\n"
             "package:com.music\npackage:com.termux\n"
             "package:com.microsoft.office.outlook\n";
    }
    if (command.starts_with("ps -A")) {
      return "USER           NAME\n"
             "root           init\n"
             "system         com.android.settings\n"
             "u0_a10         com.android.systemui\n"
             "u0_a11         com.google.android.gms.persistent\n"
             "u0_a12         org.mozilla.firefox\n"
             "u0_a13         com.android.chrome\n"
             "u0_a14         com.game:remote\n"
             "u0_a15         com.termux\n"
             "u0_a16         com.music\n"
             "u0_a17         com.coloros.weather\n"
             "u0_a18         com.microsoft.office.outlook\n"
             "u0_i19         com.isolated.app\n"
             "u0_a15         bash\n"
             "u0_a20         com.evil;reboot\n";
    }
    if (command.starts_with("dumpsys media_session")) {
      return "  package=com.music\n  state=PLAYING(3)\n";
    }
    return "";
  }
};

FreeMemory over(FakePhone& phone, std::vector<std::string> own = {}) {
  return FreeMemory(
      [&phone](const std::string& command) { return phone(command); },
      std::move(own), [] { return 1800; }, [](int) {});
}

}  // namespace

TEST(FreeMemoryTest, StopsTheUsersAppsAndKillsTheRestInTheBackground) {
  FakePhone phone;
  std::ostringstream out;
  over(phone).run(false, out);
  EXPECT_THAT(phone.commands,
              Contains("am force-stop com.android.chrome; am force-stop "
                       "com.game; am force-stop org.mozilla.firefox"));
  // Mail only in the background, so that its push goes on.
  EXPECT_THAT(phone.commands, Contains("am kill com.coloros.weather; am kill "
                                       "com.microsoft.office.outlook"));
  EXPECT_EQ(phone.commands.back(), "am kill-all");
  EXPECT_THAT(out.str(), HasSubstr("free memory: 1800 -> 1800 MB (+0 MB)"));
}

TEST(FreeMemoryTest, BrowsersOnKeepsTheBrowsers) {
  FakePhone phone;
  std::ostringstream out;
  over(phone).run(true, out);
  EXPECT_THAT(phone.commands, Contains("am force-stop com.game"));
  EXPECT_THAT(phone.commands, Not(Contains(HasSubstr("firefox"))));
  EXPECT_THAT(phone.commands, Not(Contains(HasSubstr("chrome"))));
}

TEST(FreeMemoryTest, TheProjectsAppStays) {
  FakePhone phone;
  std::ostringstream out;
  over(phone, {"com.game"}).run(false, out);
  EXPECT_THAT(phone.commands, Not(Contains(HasSubstr("com.game"))));
}

TEST(FreeMemoryTest, OnlyAppsWithAPackagesNameAreRead) {
  FakePhone phone;
  EXPECT_THAT(FreeMemory::app_processes(phone("ps -A -o USER,NAME")),
              ElementsAre("com.android.chrome", "com.android.systemui",
                          "com.coloros.weather", "com.game",
                          "com.google.android.gms.persistent",
                          "com.microsoft.office.outlook", "com.music",
                          "com.termux", "org.mozilla.firefox"));
}

TEST(FreeMemoryTest, PlayServicesArentTakenForMail) {
  // "com.google.android.gm" (Gmail) starts "com.google.android.gms" too.
  const FreeMemory::Plan plan = FreeMemory::plan(
      Set{"com.google.android.gm", "com.google.android.gms"}, {}, {}, {});
  EXPECT_THAT(plan.stopped, ElementsAre());
  EXPECT_THAT(plan.killed, ElementsAre("com.google.android.gm"));
}
