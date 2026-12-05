// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "buildview.h"

using maestro::BuildView;

namespace {

// The screen a plain view (no colors) leaves, the floor's erasures replayed:
// each `\r\x1b[2K` takes back what was on the last line.
std::string screen(std::string_view out) {
  std::string shown;
  constexpr std::string_view kErase = "\r\x1b[2K";
  for (std::size_t at = 0; at < out.size();) {
    if (out.substr(at).starts_with(kErase)) {
      const std::size_t line = shown.rfind('\n');
      shown.resize(line == std::string::npos ? 0 : line + 1);
      at += kErase.size();
      continue;
    }
    shown += out[at++];
  }
  return shown;
}

BuildView plain_view(std::size_t width) {
  return BuildView([width] { return width; }, /*colored=*/false);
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

TEST_CASE("each line: its seconds, its phase, its text, cut", "[buildview]") {
  BuildView view = plain_view(40);
  std::ostringstream out;
  view.line(out, "12:00:05   0:05  ==> configure\n");
  view.line(out, "12:00:45   0:45  ==> vcpkg\n");
  view.line(out,
            "12:01:28   1:28  [1/4] Automatic MOC and UIC for target "
            "MediaPlayerApp\n");
  const std::string shown = screen(out.str());
  CHECK(
      shown.starts_with("   5: cmake: ==> configure\n"
                        "  45: vcpkg: ==> vcpkg\n"
                        "  88: qt-moc: [1/4] Automatic MOC and …\n"));
  // Every line, the floor too, one column short of the width: none wraps.
  std::istringstream lines(shown);
  for (std::string line; std::getline(lines, line);) {
    // A UTF-8 character is one column: its continuation bytes don't count.
    const auto columns = std::ranges::count_if(line, [](char c) {
      return (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    });
    CHECK(columns <= 39);
  }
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
  CHECK(screen(out.str()).ends_with(floor));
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
  const std::string shown = screen(out.str());
  CHECK(shown.ends_with(
      "total 2:40 · cmake 5s · vcpkg 40s · C++ pch 15s · C++ unity 1:30 · "
      "linker 10s · 0 warnings · 0 errors\n"));
}

TEST_CASE("colors on a terminal", "[buildview]") {
  BuildView view([] { return 80; }, /*colored=*/true);
  std::ostringstream out;
  out << termcolor::colorize;
  view.line(out, "12:00:05   0:05  a.cpp:1:1: error: x\n");
  std::ostringstream expected;
  expected << termcolor::colorize << termcolor::magenta << "   5"
           << termcolor::reset << ": " << termcolor::cyan << "maestro"
           << termcolor::reset << ": ";
  CHECK(out.str().contains(expected.str()));
}
