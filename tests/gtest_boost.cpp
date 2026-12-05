// SPDX-License-Identifier: BSD-3-Clause

// The boost against a scripted phone shell: what it freezes, the browsers
// asked in one call, --browsers-on, the state file kept until undone, and a
// dead run's boost undone by the next one (test_boost.py's, in C++).

#include <PCH.h>

#include "boost.h"

using maestro::Boost;
using maestro::cpu_max_mhz;
using testing::ElementsAre;
using testing::HasSubstr;

namespace {

namespace fs = std::filesystem;
using Set = std::set<std::string>;

// A phone with Firefox, Chrome, YouTube, YouTube Music and a game running,
// Firefox and Chrome the browsers; it keeps every command it was given.
struct FakePhone {
  std::vector<std::string> commands;

  std::string operator()(const std::string& command) {
    commands.push_back(command);
    if (command.starts_with("pm list packages -3")) {
      return "package:org.mozilla.firefox\npackage:com.game\n";
    }
    if (command.starts_with("ps -A")) {
      return "NAME\norg.mozilla.firefox\ncom.android.chrome\n"
             "com.google.android.youtube\n"
             "com.google.android.apps.youtube.music\ncom.game\ncom.termux\n"
             "com.game:remote\n";
    }
    if (command.starts_with("for p in")) {
      // The packages asked: between "for p in " and the first ';'.
      const std::string names = command.substr(9, command.find(';') - 9) + " ";
      std::string answer;
      for (const char* browser :
           {"com.android.chrome", "org.mozilla.firefox"}) {
        if (names.contains(std::string(browser) + " ")) {
          answer += std::string(browser) + "\n";
        }
      }
      return answer;
    }
    if (command.starts_with("settings get global low_power")) return "1\n";
    if (command.starts_with("settings get system")) return "0\n";
    return "";
  }

  Set suspended() const {
    Set packages;
    for (const std::string& command : commands) {
      for (auto part : std::views::split(command, std::string_view("; "))) {
        const std::string_view text(part);
        if (text.starts_with("pm suspend ")) {
          const std::string_view rest = text.substr(11);
          packages.emplace(rest.substr(0, rest.find(' ')));
        }
      }
    }
    return packages;
  }
};

class BoostTest : public testing::Test {
 protected:
  BoostTest()
      : root_(fs::temp_directory_path() /
              ("maestro-boost-" + std::to_string(getpid()))) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~BoostTest() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Boost boost() {
    return Boost([this](const std::string& command) { return phone_(command); },
                 root_, {"com.rocha.owlview"}, [] { return 0; },
                 [] { return "?"; },
                 [this](int seconds) { slept_ += seconds; });
  }
  bool saved() const { return fs::exists(root_ / Boost::kStateFile); }

  // What a boost suspends, and that the unboost puts it all back.
  Set boosted(bool browsers_on) {
    phone_ = {};
    std::ostringstream out;
    boost().boost(browsers_on, out);
    const Set suspended = phone_.suspended();
    EXPECT_TRUE(saved());
    boost().unboost(out);
    EXPECT_FALSE(saved());
    for (const std::string& package : suspended) {
      EXPECT_TRUE(
          std::ranges::contains(phone_.commands, "pm unsuspend " + package));
    }
    // The power settings as they were: saver on, high performance off.
    EXPECT_TRUE(std::ranges::contains(phone_.commands, "cmd power set-mode 1"));
    EXPECT_TRUE(std::ranges::contains(
        phone_.commands, "settings put system high_performance_mode_on 0"));
    return suspended;
  }

  fs::path root_;
  FakePhone phone_;
  int slept_ = 0;
};

TEST(BoostChoiceTest, WhatItFreezes) {
  const Set running = {
      "com.game",  "com.android.chrome",      "com.termux",
      "com.other", "com.rocha.owlview.debug", "com.example.qtmediaplayer"};
  const Set third_party = {
      "com.game", "org.mozilla.fenix",       "com.termux",
      "com.idle", "com.rocha.owlview.debug", "com.example.qtmediaplayer"};
  // The game and Chrome run; Fenix is a Firefox, frozen running or not;
  // Termux never, an idle app is left alone, a kept one stays, and the
  // project's app (a prefix) too, and the app before OwlView, never.
  EXPECT_THAT(
      Boost::to_freeze(running, third_party, {}, {"com.rocha.owlview"}),
      ElementsAre("com.android.chrome", "com.game", "org.mozilla.fenix"));
  EXPECT_THAT(Boost::to_freeze(running, third_party, {"com.game"}, {}),
              ElementsAre("com.android.chrome", "com.rocha.owlview.debug",
                          "org.mozilla.fenix"));
}

TEST(BoostChoiceTest, BrowsersAskedOneAtATimeInOneCall) {
  FakePhone phone;
  const maestro::PhoneShell shell = [&phone](const std::string& command) {
    return phone(command);
  };
  EXPECT_EQ(Boost::browsers(shell, {"com.game", "org.mozilla.firefox",
                                    "com.android.chrome"}),
            (Set{"org.mozilla.firefox", "com.android.chrome"}));
  ASSERT_EQ(phone.commands.size(), 1U);
  EXPECT_THAT(phone.commands[0],
              HasSubstr("android.intent.category.BROWSABLE"));
  EXPECT_TRUE(Boost::browsers(shell, {}).empty());
  EXPECT_EQ(phone.commands.size(), 1U);  // Nothing to ask.
}

TEST(BoostChoiceTest, TheHomeTheKeyboardAndWhatPlays) {
  const maestro::PhoneShell shell = [](const std::string& command) {
    if (command.contains("HOME"))
      return std::string("priority=0\ncom.home/.L\n");
    if (command.contains("default_input_method")) {
      return std::string("com.keys/.Ime\n");
    }
    if (command == "dumpsys media_session") {
      return std::string(
          "  package=com.music\n    state=PLAYING(3)\n  package=com.paused\n"
          "    state=PAUSED(2)\n");
    }
    if (command == "dumpsys audio") {
      return std::string("  source:x -- pack: com.radio -- loss: none\n");
    }
    return std::string();
  };
  EXPECT_EQ(Boost::kept_packages(shell),
            (Set{"com.home", "com.keys", "com.music", "com.radio"}));
}

TEST_F(BoostTest, BrowsersOnLeavesTheBrowsersAndYoutubeRunning) {
  EXPECT_EQ(boosted(false),
            (Set{"com.android.chrome", "com.game", "org.mozilla.firefox",
                 "com.google.android.youtube",
                 "com.google.android.apps.youtube.music"}));
  // The user's request of 2026-11-16: YouTube and YouTube Music too.
  EXPECT_EQ(boosted(true), Set{"com.game"});
  EXPECT_EQ(slept_, 4);
}

TEST_F(BoostTest, ADeadRunsBoostIsUndoneByTheNext) {
  std::ofstream(root_ / Boost::kStateFile)
      << R"({"low_power":"0","high_performance_mode_on":"1",)"
         R"("frozen":["com.old"]})";
  std::ostringstream out;
  EXPECT_TRUE(boost().restore_leftover(out));
  EXPECT_THAT(out.str(), HasSubstr("1 apps unfrozen"));
  EXPECT_TRUE(std::ranges::contains(phone_.commands, "pm unsuspend com.old"));
  EXPECT_FALSE(saved());
  EXPECT_FALSE(boost().restore_leftover(out));
  // An unboost with nothing boosted says nothing.
  std::ostringstream quiet;
  boost().unboost(quiet);
  EXPECT_EQ(quiet.str(), "");
}

TEST_F(BoostTest, TheBigCoresCap) {
  std::ofstream(root_ / "max") << "1804800\n";
  EXPECT_EQ(cpu_max_mhz(root_ / "max"), "1804 MHz");
  EXPECT_EQ(cpu_max_mhz(root_ / "none"), "?");
}

}  // namespace
