// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "buildview.h"
#include "messageline.h"

using maestro::BuildView;
using maestro::LineLayout;

namespace {

// The rows a line takes on a terminal width wide, as the terminal wraps it.
std::size_t rows_of(std::string_view line, std::size_t width) {
  // A UTF-8 character is one column: its continuation bytes don't count.
  const auto columns =
      static_cast<std::size_t>(std::ranges::count_if(line, [](char c) {
        return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
      }));
  return columns == 0 ? 1 : (columns + width - 1) / width;
}

// The screen a plain view (no colors) leaves on a terminal width wide, one
// string per line (a wrapped one is still one), its escapes replayed:
// `\x1b[H` takes everything away, `\x1b[nA` goes up n rows (the view always
// lands where a line began), `\x1b[J` and `\x1b[2K` erase the cursor's line
// and what is under it. `\r` comes only before them.
std::string screen(std::string_view out, std::size_t width) {
  std::vector<std::string> lines{""};
  for (std::size_t at = 0; at < out.size();) {
    if (out.substr(at).starts_with("\x1b[")) {
      std::size_t end = at + 2;
      while (end < out.size() &&
             std::isalpha(static_cast<unsigned char>(out[end])) == 0) {
        ++end;
      }
      const std::string_view args = out.substr(at + 2, end - at - 2);
      const char command = end < out.size() ? out[end] : '\0';
      at = end + 1;
      if (command == 'H') {
        lines = {""};
      } else if (command == 'J' || command == 'K') {
        lines.back().clear();
      } else if (command == 'A') {
        std::size_t up = 0;
        std::from_chars(args.data(), args.data() + args.size(), up);
        lines.pop_back();
        while (up > 0 && !lines.empty()) {
          up -= std::min(up, rows_of(lines.back(), width));
          lines.pop_back();
        }
        lines.emplace_back();
      }
      continue;
    }
    const char c = out[at++];
    if (c == '\n') {
      lines.emplace_back();
    } else if (c != '\r') {
      lines.back() += c;
    }
  }
  std::string shown;
  for (std::size_t at = 0; at < lines.size(); ++at) {
    shown += (at == 0 ? "" : "\n") + lines[at];
  }
  return shown;
}

// How many times part is in text.
std::size_t times(std::string_view text, std::string_view part) {
  std::size_t count = 0;
  for (std::size_t at = text.find(part); at != std::string_view::npos;
       at = text.find(part, at + part.size())) {
    ++count;
  }
  return count;
}

// screen's messages whole again: each row that goes on (behind the indent)
// joined to the row before it.
std::string unwrapped(std::string_view screen) {
  std::string whole;
  const std::string goes_on = std::format("\n{}", LineLayout::kIndent);
  for (std::size_t at = 0; at < screen.size();) {
    if (screen.substr(at).starts_with(goes_on)) {
      at += goes_on.size();
      continue;
    }
    whole += screen[at++];
  }
  return whole;
}

BuildView plain_view(std::size_t width) {
  return BuildView([width] { return width; }, /*colored=*/false,
                   [] { return std::size_t{1000}; });
}

}  // namespace

TEST_CASE("the phase each line says the build is in", "[buildview]") {
  CHECK(BuildView::phase("==> configure", "maestro") == "cmake");
  CHECK(BuildView::phase("==> vcpkg", "cmake") == "vcpkg");
  CHECK(BuildView::phase("==> build (app)", "vcpkg") == "build");
  CHECK(BuildView::phase("==> boost: 1.2 s", "build") == "boost");
  // A log's tail is no step.
  CHECK(BuildView::phase("==> logs/gradle.log (its last 40 lines)", "C++") ==
        "C++");
  CHECK(BuildView::phase("[1/90] Automatic MOC and UIC for target App",
                         "build") == "qt-moc");
  CHECK(BuildView::phase("[2/90] Running qmlcachegen on Main.qml", "build") ==
        "qml");
  CHECK(BuildView::phase(
            "[3/90] Building CXX object CMakeFiles/App.dir/.rcc/qmlcache/"
            "App_Main_qml.cpp.o",
            "build") == "qml");
  CHECK(BuildView::phase("[4/90] Running rcc for resource app_raw_qml_0",
                         "build") == "qml");
  CHECK(BuildView::phase("[5/90] Running rcc for resource icons", "build") ==
        "qt-rcc");
  CHECK(BuildView::phase(
            "[6/90] Building CXX object CMakeFiles/App.dir/cmake_pch.hxx.pch",
            "build") == "C++ pch");
  CHECK(BuildView::phase("[7/90] Building CXX object CMakeFiles/App.dir/Unity/"
                         "unity_3_cxx.cxx.o",
                         "build") == "C++ unity");
  CHECK(BuildView::phase(
            "[8/90] Building CXX object CMakeFiles/App.dir/src/main.cpp.o",
            "build") == "C++");
  CHECK(BuildView::phase("[90/90] Linking CXX shared module libApp.so",
                         "C++") == "linker");
  CHECK(BuildView::phase("> Task :mergeReleaseResources", "apk") == "gradle");
  CHECK(BuildView::phase("-- Running vcpkg install", "cmake") == "vcpkg");
  // A compiler's warning stays in the phase it came in.
  CHECK(BuildView::phase("src/a.cpp:3:1: warning: unused", "C++ unity") ==
        "C++ unity");
}

TEST_CASE("a line cut to the width, an ellipsis last", "[buildview]") {
  CHECK(BuildView::cut("short", 10) == "short");
  CHECK(BuildView::cut("exactly10!", 10) == "exactly10!");
  CHECK(BuildView::cut("one too long", 11) == "one too lo…");
  // A UTF-8 character is one column, and is never split.
  CHECK(BuildView::cut("ação → feito", 6) == "ação …");
  // The tools' own colors and carriage returns don't count.
  CHECK(BuildView::cut("\x1b[1;31merror\x1b[0m: x\r", 8) == "error: x");
  CHECK(BuildView::cut("a\tb", 5) == "a b");
}

TEST_CASE("a run's time as seconds", "[buildview]") {
  CHECK(BuildView::seconds_of("0:05") == 5);
  CHECK(BuildView::seconds_of("1:43") == 103);
  CHECK(BuildView::seconds_of("1:00:01") == 3601);
  CHECK_FALSE(BuildView::seconds_of("5").has_value());
  CHECK_FALSE(BuildView::seconds_of("+3s").has_value());
}

TEST_CASE("each message: number, phase, text, its hour, then its end",
          "[buildview]") {
  BuildView view = plain_view(200);
  std::ostringstream out;
  view.line(out, "12:00:05   0:05  ==> configure\n");
  view.line(out, "12:00:45   0:45  ==> vcpkg\n");
  view.line(out,
            "12:01:28   1:28  [1/4] Automatic MOC and UIC for target App\n");
  // A message ends as the next one begins: its hour then, how long it took,
  // the run's time then and a semicolon. The last one still spins, its own
  // stopwatch after the spinner.
  CHECK(
      screen(out.str(), 200)
          .starts_with("#1 cmake: ==> configure 12:00:05 12:00:45 +40s 0:45;\n"
                       "#2 vcpkg: ==> vcpkg 12:00:45 12:01:28 +43s 1:28;\n"
                       "#3 qt-moc: [1/4] Automatic MOC and UIC for target App "
                       "12:01:28 ⠋ +0s\n"));
}

TEST_CASE("the spinner turns each tick, the stopwatch counts, in place",
          "[buildview]") {
  BuildView view = plain_view(80);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build (app)\n");
  view.tick(out, 1);
  view.tick(out, 2);
  const std::string shown = screen(out.str(), 80);
  CHECK(shown.starts_with("#1 build: ==> build (app) 12:00:00 ⠹ +2s\n"));
  CHECK(times(shown, "#1 ") == 1);
}

TEST_CASE("the date once: the first message, and a new day", "[buildview]") {
  BuildView view = plain_view(200);
  std::ostringstream out;
  view.line(out, "09/12/2026 23:59:50   0:00  ==> build\n");
  view.line(out, "09/12/2026 23:59:58   0:08  a\n");
  view.line(out, "10/12/2026 00:00:03   0:13  b\n");
  CHECK(screen(out.str(), 200)
            .starts_with("#1 build: ==> build 09/12/2026 23:59:50 23:59:58 "
                         "+8s 0:08;\n"
                         "#2 build: a 23:59:58 10/12/2026 00:00:03 +5s "
                         "0:13;\n"
                         "#3 build: b 10/12/2026 00:00:03 ⠋ +0s\n"));
}

TEST_CASE("a long message goes on in rows behind an indent", "[buildview]") {
  BuildView view = plain_view(20);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build\n");
  view.line(out, "12:00:01   0:01  a message much longer than twenty\n");
  view.tick(out, 2);
  view.tick(out, 3);
  const std::string shown = screen(out.str(), 20);
  std::istringstream lines(shown);
  for (std::string line; std::getline(lines, line);) {
    // Every row one column short of the width: the view breaks them.
    const auto columns = std::ranges::count_if(line, [](char c) {
      return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    });
    CHECK(columns <= 19);
    // A row that goes on starts behind the indent; a message, with #.
    CHECK((line.starts_with('#') || line.starts_with(LineLayout::kIndent) ||
           line.starts_with("build")));
  }
  // Whole, not cut, once.
  CHECK(unwrapped(shown).contains(
      "#2 build: a message much longer than twenty 12:00:01 ⠹ +2s\n"));
  CHECK(times(shown, "#1 ") == 1);
  CHECK(times(shown, "#2 ") == 1);
}

TEST_CASE("an empty line waits for the open message to end", "[buildview]") {
  BuildView view = plain_view(200);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> clean\n");
  view.line(out, "12:00:01   0:01  ==> clean: 1.6 s\n");
  view.line(out, "\n");
  view.line(out, "12:00:01   0:01  ==> vcpkg (arm64-termux)\n");
  CHECK(screen(out.str(), 200)
            .starts_with("#1 clean: ==> clean 12:00:00 12:00:01 +1s 0:01;\n"
                         "#2 clean: ==> clean: 1.6 s 12:00:01 12:00:01 +0s "
                         "0:01;\n"
                         "\n"
                         "#3 vcpkg: ==> vcpkg (arm64-termux) 12:00:01 ⠋ "
                         "+0s\n"));
}

TEST_CASE("a line that isn't the view's goes above the open message",
          "[buildview]") {
  BuildView view = plain_view(80);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build\n");
  view.clear(out);
  out << "\nmaestro: stopping the run\n";
  view.tick(out, 1);
  CHECK(screen(out.str(), 80)
            .starts_with("\nmaestro: stopping the run\n"
                         "#1 build: ==> build 12:00:00 ⠙ +1s\n"));
}

TEST_CASE("leaving: the open message stays, without its spinner",
          "[buildview]") {
  BuildView view = plain_view(80);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build\n");
  view.tick(out, 5);
  view.leave(out);
  // No floor under it: the terminal's next line is free.
  CHECK(screen(out.str(), 80) == "#1 build: ==> build 12:00:00 … +5s\n");
}

TEST_CASE("a new width: the screen drawn again from the messages kept",
          "[buildview]") {
  std::size_t width = 80;
  BuildView view([&width] { return width; }, /*colored=*/false,
                 [] { return std::size_t{10}; });
  std::ostringstream out;
  for (int second = 0; second < 12; ++second) {
    view.line(out, std::format("12:00:{:02}   0:{:02}  step {}\n", second,
                               second, second + 1));
  }
  view.tick(out, 12);
  CHECK_FALSE(out.str().contains("\x1b[H"));
  // A pinch: half the columns.
  width = 40;
  view.tick(out, 13);
  view.tick(out, 14);
  const std::string text = out.str();
  // Drawn again once, not at every tick.
  CHECK(times(text, "\x1b[H") == 1);
  const std::string shown = screen(text, 40);
  // What is on the screen fits its ten rows: the newest messages, the open
  // one (the twelfth) and the floor last.
  std::size_t used = 0;
  std::istringstream lines(shown);
  for (std::string line; std::getline(lines, line);) used += rows_of(line, 40);
  CHECK(used <= 10);
  const std::string whole = unwrapped(shown);
  CHECK(whole.contains("#11 maestro: step 11 12:00:10 12:00:11 +1s 0:11;\n"));
  // Three ticks: the spinner's fourth frame; three seconds open.
  CHECK(whole.contains("#12 maestro: step 12 12:00:11 ⠸ +3s\n"));
  CHECK_FALSE(shown.contains("#1 "));
  CHECK(shown.ends_with(view.floor(14)));
}

TEST_CASE("the floor: phase, progress, warnings, the stopwatch last",
          "[buildview]") {
  BuildView view = plain_view(60);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build (app)\n");
  view.line(out,
            "12:01:43   1:43  [30/120] Building CXX object a/Unity/"
            "unity_0_cxx.cxx.o\n");
  view.line(out, "12:01:44   1:44  a.cpp:1:1: warning: x\n");
  view.tick(out, 110);
  const std::string floor = view.floor(110);
  CHECK(floor.starts_with("C++ unity [30/120] 25% · 1 warnings · 0 errors"));
  CHECK(floor.ends_with(" 1:50"));
  CHECK(floor.size() == 59 + 2 * 1);  // two `·`, two bytes each
  // The floor is the screen's last line, without a newline under it.
  CHECK(screen(out.str(), 60).ends_with(floor));
}

TEST_CASE("the floor in a narrow window: shorter words, never cut counts",
          "[buildview]") {
  // The phone's split window (2026-12-10): "0 warnings · 0 err…".
  const auto floor_at = [](std::size_t width) {
    BuildView view = plain_view(width);
    std::ostringstream out;
    view.line(out, "12:00:00   0:00  ==> vcpkg\n");
    view.tick(out, 1225);
    return view.floor(1225);
  };
  CHECK(floor_at(60).starts_with("vcpkg · 0 warnings · 0 errors"));
  CHECK(floor_at(30).starts_with("vcpkg · 0 warn · 0 err"));
  CHECK(floor_at(24).starts_with("vcpkg · 0w · 0e"));
  for (const std::size_t width : {60, 30, 24}) {
    CAPTURE(width);
    CHECK(floor_at(width).ends_with("20:25"));
    CHECK_FALSE(floor_at(width).contains("…"));
  }
}

TEST_CASE("the run's end: the floor becomes the summary", "[buildview]") {
  BuildView view = plain_view(200);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> configure\n");
  view.line(out, "12:00:05   0:05  ==> vcpkg\n");
  view.line(out,
            "12:00:45   0:45  [1/3] Building CXX object x/cmake_pch.hxx.pch\n");
  view.line(
      out,
      "12:01:00   1:00  [2/3] Building CXX object x/Unity/unity_0_cxx.cxx.o\n");
  view.line(out,
            "12:02:30   2:30  [3/3] Linking CXX shared module libApp.so\n");
  view.finish(out, 160);
  const std::string shown = screen(out.str(), 200);
  // The last message ends with the run, then the summary.
  CHECK(shown.ends_with(
      "#5 linker: [3/3] Linking CXX shared module libApp.so 12:02:30 "
      "12:02:40 +10s 2:40;\n"
      "total 2:40 · cmake 5s · vcpkg 40s · C++ pch 15s · C++ unity 1:30 · "
      "linker 10s · 0 warnings · 0 errors\n"));
}

TEST_CASE("colors on a terminal: each part its own", "[buildview]") {
  BuildView view([] { return 80; }, /*colored=*/true,
                 [] { return std::size_t{24}; });
  std::ostringstream out;
  out << termcolor::colorize;
  view.line(out, "12:00:05   0:05  a.cpp:1:1: error: x\n");
  // A part in its colors, then reset, as the terminal gets it.
  const auto part = [](std::initializer_list<maestro::Paint> paints,
                       std::string_view text) {
    std::ostringstream want;
    want << termcolor::colorize;
    for (const maestro::Paint paint : paints) want << paint;
    want << text << termcolor::reset;
    return want.str();
  };
  // Open, under a minute: the theme's background (a dark purple; the user,
  // 2026-12-12: "faz um roxo escuro de fundo"), each part's color for a
  // dark one, the error's text bold red.
  const std::string open = out.str();
  constexpr maestro::Paint kBack = maestro::kPaper<0x26, 0x1b, 0x3a>;
  CHECK(open.contains(part({kBack, maestro::kInk<215, 215, 215>}, "#1")));
  CHECK(open.contains(part({kBack, maestro::kInk<140, 230, 255>}, "maestro:")));
  CHECK(open.contains(part(
      {kBack, maestro::kInk<255, 255, 255>, termcolor::bold, termcolor::red},
      "a.cpp:1:1: error: x")));
  CHECK(open.contains(part({kBack, maestro::kInk<185, 210, 255>}, "12:00:05")));
  CHECK(open.contains(part({kBack, maestro::kInk<255, 230, 120>}, "+0s")));
  // Done after five minutes: the dark wine under every part, light colors
  // on it, the error's weight.
  view.line(out, "12:05:05   5:05  next\n");
  const std::string done = out.str();
  constexpr maestro::Paint kWine = maestro::kPaper<94, 18, 36>;
  CHECK(done.contains(part({kWine, maestro::kInk<215, 215, 215>}, "#1")));
  CHECK(done.contains(part({kWine}, " ")));
  CHECK(done.contains(part({kWine, maestro::kInk<255, 255, 255>,
                            termcolor::bold, termcolor::underline},
                           "a.cpp:1:1: error: x")));
  CHECK(done.contains(part({kWine, maestro::kInk<255, 230, 120>}, "+5:00")));
  CHECK(done.contains(part({kWine, maestro::kInk<170, 255, 170>}, "5:05;")));
}
