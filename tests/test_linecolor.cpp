// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "linecolor.h"

using maestro::LineColor;
using Kind = maestro::LineColor::Kind;

namespace {

using Color = std::ostream& (*)(std::ostream&);

// A stream that takes termcolor's colors though it is no terminal: as a
// terminal gets them (ANSI on POSIX; none on Windows, where they are the
// console's).
class Screen {
 public:
  Screen() { out_ << termcolor::colorize; }
  std::ostream& out() { return out_; }
  std::string str() const { return out_.str(); }

 private:
  std::ostringstream out_;
};

std::string painted(LineColor& colors, std::string_view line) {
  Screen screen;
  colors.paint(screen.out(), line);
  return screen.str();
}

// text in the colors, then reset, as a terminal gets it.
std::string colored(std::initializer_list<Color> colors,
                    std::string_view text) {
  Screen screen;
  for (const Color color : colors) screen.out() << color;
  screen.out() << text << termcolor::reset;
  return screen.str();
}

// text without its ANSI colors: what the screen shows as letters.
std::string plain(std::string_view text) {
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\033') {
      const std::size_t end = text.find('m', i);
      if (end == std::string_view::npos) break;
      i = end;
      continue;
    }
    out.push_back(text[i]);
  }
  return out;
}

}  // namespace

TEST_CASE("each line gets the time since the one before", "[linecolor]") {
  LineColor colors;
  const std::string first = painted(colors, "12:00:00   0:00  ==> build\n");
  const std::string second = painted(colors, "12:00:08   0:08  [1/2] x.cpp\n");
  const std::string third = painted(colors, "12:00:40   0:40  [2/2] y.cpp\n");
  CHECK(plain(first) == "12:00:00   0:00    +0s  ==> build\n");
  CHECK(plain(second) == "12:00:08   0:08    +8s  [1/2] x.cpp\n");
  CHECK(plain(third) == "12:00:40   0:40   +32s  [2/2] y.cpp\n");
  CHECK(first.contains(colored({termcolor::dark}, "   +0s")));
  CHECK(second.contains(colored({termcolor::yellow}, "   +8s")));
  CHECK(third.contains(colored({termcolor::red}, "  +32s")));
  // Every column a color of its own.
  CHECK(first.starts_with(colored({termcolor::blue}, "12:00:00") + " " +
                          colored({termcolor::magenta}, "  0:00") + " "));
}

TEST_CASE("a minute or more, and past midnight", "[linecolor]") {
  LineColor colors;
  painted(colors, "23:59:00   1:00  a\n");
  CHECK(plain(painted(colors, "00:00:30   2:30  b\n")).contains("+1:30"));
  Screen screen;
  LineColor::took(screen.out(), 3725);
  CHECK(screen.str() == colored({termcolor::red}, "+1:02:05"));
}

TEST_CASE("the text takes the color of its kind", "[linecolor]") {
  LineColor colors;
  CHECK(painted(colors, "10:00:00   0:01  ==> sign\n")
            .contains(colored({termcolor::bold, termcolor::cyan}, "==> sign")));
  CHECK(
      painted(colors, "10:00:00   0:01  FAILED: x.o\n")
          .contains(colored({termcolor::bold, termcolor::red}, "FAILED: x.o")));
  CHECK(painted(colors, "10:00:00   0:01  a.cpp:3: error: no\n")
            .contains(colored({termcolor::bold, termcolor::red},
                              "a.cpp:3: error: no")));
  CHECK(painted(colors, "10:00:00   0:01  a.cpp:3: warning: x\n")
            .contains(colored({termcolor::yellow}, "a.cpp:3: warning: x")));
  CHECK(painted(colors, "10:00:00   3:00  Done in 3:00\n")
            .contains(colored({termcolor::green}, "Done in 3:00")));
  // -Werror in a command line is no error, nor "errors" one.
  CHECK(painted(colors, "10:00:00   0:01  clang -Werror x.cpp\n")
            .ends_with("  clang -Werror x.cpp\n"));
  CHECK(LineColor::kind("clang -Werror x.cpp") == Kind::kPlain);
  CHECK(LineColor::kind("0 errors") == Kind::kPlain);
  CHECK(LineColor::kind("Error: x") == Kind::kError);
  CHECK(LineColor::kind("w: x.kt: deprecated") == Kind::kWarning);
  // A CMake probe's answer: FindThreads on Android, every configure.
  CHECK(
      LineColor::kind("-- Performing Test CMAKE_HAVE_LIBC_PTHREAD - Failed") ==
      Kind::kPlain);
  CHECK(painted(colors,
                "10:53:00   1:21  -- Performing Test CMAKE_HAVE_LIBC_PTHREAD "
                "- Failed\n")
            .ends_with("  -- Performing Test CMAKE_HAVE_LIBC_PTHREAD - "
                       "Failed\n"));
  CHECK(LineColor::kind("-- Build files failed to write") == Kind::kError);
}

TEST_CASE("a stamp with its date, and one without", "[linecolor]") {
  const auto dated =
      LineColor::split("09/12/2026 16:10:41   0:42  ==> build (app)");
  REQUIRE(dated.has_value());
  CHECK(dated->date == LineColor::Date{.day = 9, .month = 12, .year = 2026});
  CHECK(dated->hours == 16);
  CHECK(dated->minutes == 10);
  CHECK(dated->seconds == 41);
  CHECK(dated->run == "0:42");
  CHECK(dated->text == "==> build (app)");
  // Logs before 2026-12-09: the hour alone.
  const auto old = LineColor::split("16:10:41   0:42  ==> build (app)");
  REQUIRE(old.has_value());
  CHECK_FALSE(old->date.has_value());
  CHECK(old->text == "==> build (app)");
  CHECK(LineColor::day({.day = 9, .month = 12, .year = 2026}) == "09/12/2026");
  // The date painted before the hour.
  LineColor colors;
  CHECK(plain(painted(colors, "09/12/2026 16:10:41   0:42  x\n"))
            .starts_with("09/12/2026 16:10:41   0:42"));
}

TEST_CASE("lines without a stamp", "[linecolor]") {
  LineColor colors;
  CHECK(painted(colors, "\n") == "\n");
  CHECK(painted(colors, "plain\n") == "plain\n");
  CHECK(painted(colors, "plain") == "plain");
  CHECK(painted(colors, "maestro: no adb\n") ==
        colored({termcolor::bold, termcolor::red}, "maestro: no adb") + "\n");
  CHECK(painted(colors, "buildApk: no adb\n") ==
        colored({termcolor::bold, termcolor::red}, "buildApk: no adb") + "\n");
  // A stamp's run followed by one space only is no stamp.
  CHECK(painted(colors, "12:00:00 0:00 x\n") == "12:00:00 0:00 x\n");
}

TEST_CASE("off a terminal, no colors at all", "[linecolor]") {
  // A stream termcolor wasn't told to color: what a pipe or a file gets.
  std::ostringstream out;
  LineColor colors;
  colors.paint(out, "12:00:00   0:00  ==> build\n");
  CHECK(out.str() == "12:00:00   0:00    +0s  ==> build\n");
}
