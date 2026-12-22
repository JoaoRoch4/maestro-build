// SPDX-License-Identifier: BSD-3-Clause

// The build's window: the buttons on top act on the build, the log's
// messages under them, the floor last; Lock follows the end or leaves the
// log where it was.

#include <PCH.h>

#include "buildpage.h"

using maestro::BuildPage;
using maestro::RunState;

namespace {

// The build's controls, counted.
class FakeControls : public maestro::BuildControls {
 public:
  void stop() override { calls.emplace_back("stop"); }
  void pause() override { calls.emplace_back("pause"); }
  void resume() override { calls.emplace_back("resume"); }
  void copy_log() override { calls.emplace_back("copy-log"); }
  void copy_error() override { calls.emplace_back("copy-error"); }
  void background() override { calls.emplace_back("background"); }
  void closed(std::string summary) override {
    calls.emplace_back("closed");
    last_summary = std::move(summary);
  }

  std::vector<std::string> calls;
  std::string last_summary;
};

// The page drawn on a screen width wide and height high: twice, as the
// loop does, so the second frame knows the log's area from the first.
ftxui::Screen drawn(BuildPage& page, int width, int height) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width),
                                      ftxui::Dimension::Fixed(height));
  ftxui::Render(screen, page.component()->Render());
  screen.Clear();
  ftxui::Render(screen, page.component()->Render());
  return screen;
}

// The screen's rows, one string each.
std::vector<std::string> rows_of(const ftxui::Screen& screen) {
  std::vector<std::string> rows;
  for (int y = 0; y < screen.dimy(); ++y) {
    std::string row;
    for (int x = 0; x < screen.dimx(); ++x) {
      const std::string& cell = screen.CellAt(x, y).character;
      row += cell.empty() ? " " : cell;
    }
    rows.push_back(row);
  }
  return rows;
}

// Whether any row has text.
bool shows(const ftxui::Screen& screen, std::string_view text) {
  return std::ranges::any_of(rows_of(screen), [text](const std::string& row) {
    return row.contains(text);
  });
}

// A control of the page, pressed by its id as an agent would.
void press(BuildPage& page, std::string_view id) {
  for (const maestro::Control& control : page.controls()) {
    if (control.id == id) {
      control.press();
      return;
    }
  }
  FAIL("no control " << id);
}

// The label of a control of the page.
std::string label_of(BuildPage& page, std::string_view id) {
  for (const maestro::Control& control : page.controls()) {
    if (control.id == id) return control.label;
  }
  return {};
}

// count lines of the log, numbered from first.
void lines(BuildPage& page, int first, int count) {
  for (int n = first; n < first + count; ++n) {
    page.append(std::format("12:{:02}:{:02}   {}:{:02}  line {}\n", n / 60,
                            n % 60, n / 60, n % 60, n));
  }
}

}  // namespace

TEST_CASE("the build's window: buttons on top, the log, the floor",
          "[buildpage]") {
  FakeControls controls;
  BuildPage page("android-max", controls);
  page.append("09/12/2026 12:00:00   0:00  ==> clean\n");
  page.append("09/12/2026 12:00:01   0:01  ==> vcpkg (arm64-termux)\n");
  page.tick(2);
  const ftxui::Screen screen = drawn(page, 70, 10);
  const std::vector<std::string> rows = rows_of(screen);
  // The buttons, the first row.
  CHECK(rows[0].contains("Stop"));
  CHECK(rows[0].contains("Pause"));
  CHECK(rows[0].contains("Lock"));
  CHECK(rows[0].contains("Background"));
  // The messages, numbered, in the window.
  CHECK(shows(screen, "#1 clean: ==> clean"));
  CHECK(shows(screen, "#2 vcpkg: ==> vcpkg (arm64-termux)"));
  // The floor, the last row.
  CHECK(rows.back().contains("warnings"));
  CHECK(page.title().contains("android-max"));
}

TEST_CASE("the buttons act on the build, as an agent presses them",
          "[buildpage]") {
  FakeControls controls;
  BuildPage page("android-max", controls);
  // Pause becomes Resume until it is pressed again.
  press(page, "pause");
  CHECK(page.state() == RunState::kPaused);
  CHECK(label_of(page, "pause") == "Resume");
  press(page, "pause");
  CHECK(page.state() == RunState::kRunning);
  CHECK(label_of(page, "pause") == "Pause");
  // Stopped, the build is over: neither Stop nor Pause is there any more.
  press(page, "stop");
  CHECK(page.state() == RunState::kEnded);
  CHECK(label_of(page, "stop").empty());
  CHECK(label_of(page, "pause").empty());
  CHECK(label_of(page, "background") == "Close");
  press(page, "background");
  CHECK(controls.calls ==
        std::vector<std::string>{"pause", "resume", "stop", "background"});
}

TEST_CASE("Lock: on, the log follows its end; off, it stays where it was",
          "[buildpage]") {
  FakeControls controls;
  BuildPage page("termux", controls);
  lines(page, 0, 40);
  // Locked from the start: the last lines shown.
  CHECK(page.locked());
  CHECK(shows(drawn(page, 50, 10), "line 39"));
  // Unlocked, new lines don't move it.
  press(page, "lock");
  CHECK_FALSE(page.locked());
  lines(page, 40, 10);
  ftxui::Screen still = drawn(page, 50, 10);
  CHECK(shows(still, "line 39"));
  CHECK_FALSE(shows(still, "line 49"));
  // The arrows move it, and it stays unlocked.
  const std::size_t before = page.top();
  page.component()->OnEvent(ftxui::Event::ArrowUp);
  CHECK(page.top() == before - 1);
  CHECK_FALSE(page.locked());
  // Locked again: to the end.
  press(page, "lock");
  CHECK(page.locked());
  CHECK(shows(drawn(page, 50, 10), "line 49"));
  // Scrolling up while locked unlocks it.
  page.component()->OnEvent(ftxui::Event::PageUp);
  CHECK_FALSE(page.locked());
  // End locks it.
  page.component()->OnEvent(ftxui::Event::End);
  CHECK(page.locked());
}

TEST_CASE("the run's end: the summary on the floor, the buttons it has",
          "[buildpage]") {
  FakeControls controls;
  BuildPage page("termux", controls);
  page.append("12:00:00   0:00  ==> clean\n");
  // While the worker builds, the tab can't be closed (Stop or Background).
  CHECK_FALSE(page.closable());
  page.ended(65, 0);
  CHECK(page.state() == RunState::kEnded);
  CHECK(page.closable());
  const ftxui::Screen screen = drawn(page, 70, 8);
  CHECK(rows_of(screen).back().contains("total 1:05"));
  // What the terminal gets when the window goes.
  CHECK(page.summary().contains("total 1:05"));
  // Nothing left to stop or pause.
  CHECK(label_of(page, "stop").empty());
  CHECK(label_of(page, "pause").empty());
  CHECK_FALSE(label_of(page, "lock").empty());
}

TEST_CASE("a closed tab hands its summary over before it goes", "[buildpage]") {
  // The user closed an ended build's tab (C-x k) and pressed Build again:
  // the window then printed the summary of a page the Shell had already
  // destroyed, and maestro died in std::format (lldb-dap, 2026-12-18).
  FakeControls controls;
  {
    BuildPage page("termux", controls);
    page.append("12:00:00   0:00  ==> clean\n");
    page.ended(65, 0);
    // Drawn once, as the window does: the summary fits its width.
    static_cast<void>(drawn(page, 70, 8));
    CHECK(controls.calls.empty());
  }
  REQUIRE(controls.calls == std::vector<std::string>{"closed"});
  CHECK(controls.last_summary.contains("total 1:05"));
}

TEST_CASE("Copy log: there while it builds and after, its answer shown",
          "[buildpage]") {
  FakeControls controls;
  BuildPage page("android-max", controls);
  page.append("12:00:00   0:00  ==> clean\n");
  CHECK(rows_of(drawn(page, 60, 10))[0].contains("Copy log"));
  press(page, "copy-log");
  CHECK(controls.calls == std::vector<std::string>{"copy-log"});
  // It changes nothing of the build.
  CHECK(page.state() == RunState::kRunning);
  CHECK(shows(drawn(page, 60, 10), "copying the log"));
  // The window's answer takes its place; a path too long for the line wraps.
  page.note(
      "log copied: "
      "/storage/emulated/0/Download/buildApk-android-max-20261222-041745.log");
  const ftxui::Screen copied = drawn(page, 60, 12);
  CHECK(shows(copied, "log copied:"));
  CHECK(shows(copied, "20261222-041745.log"));
  CHECK_FALSE(shows(copied, "copying the log"));
  CHECK(shows(copied, "==> clean"));
  // The run over, its log is what is wanted most.
  page.ended(65, 1);
  CHECK(label_of(page, "copy-log") == "Copy log");
}

TEST_CASE("Copy error: only for a run that ended with one", "[buildpage]") {
  FakeControls controls;
  BuildPage page("android-max", controls);
  page.append("12:00:01   0:01  FAILED: src/a.cpp.o\n");
  // Still building: its block isn't whole yet.
  CHECK(label_of(page, "copy-error").empty());
  page.ended(65, 1);
  CHECK(label_of(page, "copy-error") == "Copy error");
  // Every button in a phone's width.
  CHECK(rows_of(drawn(page, 48, 10))[0].contains("Close"));
  press(page, "copy-error");
  CHECK(controls.calls == std::vector<std::string>{"copy-error"});

  BuildPage good("android-max", controls);
  good.append("12:00:01   0:01  -Werror=thread-safety is on\n");
  good.ended(65, 0);
  CHECK(label_of(good, "copy-error").empty());
}
