// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "buildview.h"

using maestro::BuildView;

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
  // the run's time then and a semicolon. The last one still spins.
  CHECK(
      screen(out.str(), 200)
          .starts_with("#1 cmake: ==> configure 12:00:05 12:00:45 +40s 0:45;\n"
                       "#2 vcpkg: ==> vcpkg 12:00:45 12:01:28 +43s 1:28;\n"
                       "#3 qt-moc: [1/4] Automatic MOC and UIC for target App "
                       "12:01:28 ⠋\n"));
}

TEST_CASE("the spinner turns each tick, the last message drawn in place",
          "[buildview]") {
  BuildView view = plain_view(80);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build (app)\n");
  view.tick(out, 1);
  view.tick(out, 2);
  const std::string shown = screen(out.str(), 80);
  CHECK(shown.starts_with("#1 build: ==> build (app) 12:00:00 ⠹\n"));
  CHECK(times(shown, "#1 ") == 1);
}

TEST_CASE("a long message wraps, and is drawn again in place", "[buildview]") {
  BuildView view = plain_view(20);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build\n");
  view.line(out, "12:00:01   0:01  a message much longer than twenty\n");
  view.tick(out, 2);
  view.tick(out, 3);
  const std::string shown = screen(out.str(), 20);
  // Whole, not cut: the terminal wraps it.
  CHECK(
      shown.contains("#2 build: a message much longer than twenty 12:00:01 "
                     "⠹\n"));
  CHECK(times(shown, "#1 ") == 1);
  CHECK(times(shown, "#2 ") == 1);
}

TEST_CASE("the rows a line takes", "[buildview]") {
  CHECK(BuildView::rows("", 10) == 1);
  CHECK(BuildView::rows("abc", 10) == 1);
  // Filled to the edge: the view adds a space, so a row more.
  CHECK(BuildView::rows("0123456789", 10) == 2);
  CHECK(BuildView::rows("0123456789a", 10) == 2);
  // A UTF-8 character is one column.
  CHECK(BuildView::rows("ação", 3) == 2);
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
                         "#3 vcpkg: ==> vcpkg (arm64-termux) 12:00:01 ⠋\n"));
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
                         "#1 build: ==> build 12:00:00 ⠙\n"));
}

TEST_CASE("leaving: the open message stays, without its spinner",
          "[buildview]") {
  BuildView view = plain_view(80);
  std::ostringstream out;
  view.line(out, "12:00:00   0:00  ==> build\n");
  view.tick(out, 5);
  view.leave(out);
  // No floor under it: the terminal's next line is free.
  CHECK(screen(out.str(), 80) == "#1 build: ==> build 12:00:00 …\n");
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
  CHECK(shown.contains("#11 maestro: step 11 12:00:10 12:00:11 +1s 0:11;\n"));
  // Three ticks: the spinner's fourth frame.
  CHECK(shown.contains("#12 maestro: step 12 12:00:11 ⠸\n"));
  CHECK_FALSE(shown.contains("#1 "));
  CHECK(shown.ends_with(view.floor(14)));
}

TEST_CASE("the background by how long a message took", "[buildview]") {
  using Rgb = BuildView::Rgb;
  constexpr Rgb kGreen{.r = 25, .g = 135, .b = 45};
  constexpr Rgb kYellow{.r = 220, .g = 190, .b = 0};
  constexpr Rgb kWine{.r = 94, .g = 18, .b = 36};
  constexpr Rgb kRed{.r = 255, .g = 0, .b = 0};
  CHECK(BuildView::heat(0) == kGreen);
  CHECK(BuildView::heat(-3) == kGreen);
  CHECK(BuildView::heat(150) == kYellow);
  CHECK(BuildView::heat(299) != kWine);
  CHECK(BuildView::heat(300) == kWine);
  // From five to fifteen minutes, lighter to the red.
  CHECK(BuildView::heat(600).r > kWine.r);
  CHECK(BuildView::heat(600).r < kRed.r);
  CHECK(BuildView::heat(900) == kRed);
  CHECK(BuildView::heat(5000) == kRed);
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

TEST_CASE("colors on a terminal: the whole line on its shade", "[buildview]") {
  BuildView view([] { return 80; }, /*colored=*/true,
                 [] { return std::size_t{24}; });
  std::ostringstream out;
  out << termcolor::colorize;
  view.line(out, "12:00:05   0:05  a.cpp:1:1: error: x\n");
  // Open: green (no time yet), white text, an error's bold and underline.
  std::ostringstream open;
  open << termcolor::colorize
       << termcolor::on_color<
              25, 135, 45> << termcolor::color<255, 255, 255> << termcolor::bold
       << termcolor::underline << "#1 maestro: a.cpp:1:1: error: x 12:00:05 ⠋"
       << termcolor::reset << '\n';
  CHECK(out.str().contains(open.str()));
  // Done after five minutes: the dark wine.
  view.line(out, "12:05:05   5:05  next\n");
  std::ostringstream done;
  done << termcolor::colorize
       << termcolor::on_color<
              94, 18, 36> << termcolor::color<255, 255, 255> << termcolor::bold
       << termcolor::underline
       << "#1 maestro: a.cpp:1:1: error: x 12:00:05 12:05:05 +5:00 5:05;"
       << termcolor::reset << '\n';
  CHECK(out.str().contains(done.str()));
}
