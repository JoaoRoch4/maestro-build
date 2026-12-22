// SPDX-License-Identifier: BSD-3-Clause

// One build at a time (the user, 2026-12-18: "corrige ele interomper a
// build ou iniciar duas builds por que clicou na aba build", "ou clicando
// em build na janela antiga em custom build"): every Build in the windows
// (the menu's, Build Config's, Custom Build's, Again) waits while a build
// runs, in this window or left in the background, and says why; what only
// follows or ends that build (Tail, Stop) still goes when it's another's.

#include <PCH.h>

#include "buildconfig.h"
#include "buildpage.h"
#include "custombuild.h"
#include "mainmenu.h"
#include "menu_model.h"
#include "modal.h"
#include "options.h"
#include "shell.h"

using maestro::BuildConfigPage;
using maestro::BuildPage;
using maestro::Control;
using maestro::CustomBuildModal;
using maestro::MainMenu;
using maestro::MenuAction;
using maestro::MenuModel;
using maestro::Options;
using maestro::PreviousBuild;
using maestro::RunState;
using maestro::Shell;
using maestro::ShellHooks;

namespace {

// Where a build is, as the Shell's hooks tell it.
struct Running {
  bool here = false;   // The window's own build.
  bool other = false;  // One left in the background, or another maestro's.
};

ShellHooks hooks_of(const Running& running) {
  return {
      .size = [] { return ftxui::Dimensions{.dimx = 100, .dimy = 40}; },
      .now = [] { return std::chrono::steady_clock::time_point{}; },
      .build_running = [&running] { return running.here; },
      .other_run = [&running] { return running.other; },
  };
}

// A page's control with id, pressed as an agent presses it.
bool press(std::vector<Control> controls, std::string_view id) {
  for (Control& control : controls) {
    if (control.id != id) continue;
    control.press();
    return true;
  }
  return false;
}

// The id of the modal shown, "" for none.
std::string modal_id(Shell& shell) {
  return shell.modal() != nullptr ? shell.modal()->id() : std::string();
}

// The doubles the controls of the build's window count.
class FakeControls : public maestro::BuildControls {
 public:
  void stop() override {}
  void pause() override {}
  void resume() override {}
  void copy_log() override {}
  void copy_error() override {}
  void background() override {}
  void closed(std::string /*summary*/) override {}
};

}  // namespace

TEST_CASE("the menu's Build starts a build when none runs", "[buildguard]") {
  Running running;
  Shell shell(hooks_of(running));
  MenuModel model(Options{}, true);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  REQUIRE(press(shell.menu().controls(), "build"));
  CHECK(shell.outcome() == MenuAction::kBuild);
  CHECK(modal_id(shell).empty());
}

TEST_CASE("the menu's Build waits for the window's build", "[buildguard]") {
  Running running{.here = true};
  Shell shell(hooks_of(running));
  MenuModel model(Options{}, true);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  REQUIRE(press(shell.menu().controls(), "build"));
  CHECK_FALSE(shell.outcome().has_value());
  CHECK_FALSE(shell.done());
  CHECK(modal_id(shell) == "build-running");
  // Exit still asks first, and its OK is the way out.
  shell.close_modal();
  shell.quit();
  CHECK(shell.outcome() == MenuAction::kQuit);
}

TEST_CASE("a build in the background: Build and Again wait, Tail and Stop go",
          "[buildguard]") {
  Running running{.other = true};
  {
    Shell shell(hooks_of(running));
    MenuModel model(Options{}, true);
    shell.set_menu(std::make_unique<MainMenu>(shell, model));
    REQUIRE(press(shell.menu().controls(), "build"));
    CHECK_FALSE(shell.outcome().has_value());
    CHECK(modal_id(shell) == "another-run");
    shell.close_modal();
    shell.finish(MenuAction::kAgain);
    CHECK_FALSE(shell.outcome().has_value());
    CHECK(modal_id(shell) == "another-run");
  }
  // Following it, or ending it, is what the message offers.
  for (const MenuAction action : {MenuAction::kTail, MenuAction::kStop}) {
    Shell shell(hooks_of(running));
    shell.finish(action);
    CHECK(shell.outcome() == action);
  }
}

TEST_CASE("Build Config's Build, in a tab opened before, waits too",
          "[buildguard]") {
  Running running;
  Shell shell(hooks_of(running));
  MenuModel model(Options{}, true);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  shell.open(std::make_unique<BuildConfigPage>(shell, model));
  // The build started from elsewhere while the tab stayed open.
  running.here = true;
  REQUIRE(press(shell.active_tab()->controls(), "config-build"));
  CHECK_FALSE(shell.outcome().has_value());
  CHECK(modal_id(shell) == "build-running");
  shell.close_modal();
  // The same in the background.
  running = Running{.other = true};
  REQUIRE(press(shell.active_tab()->controls(), "config-build"));
  CHECK(modal_id(shell) == "another-run");
  shell.close_modal();
  // Ended: the same button builds.
  running = Running{};
  REQUIRE(press(shell.active_tab()->controls(), "config-build"));
  CHECK(shell.outcome() == MenuAction::kBuild);
}

TEST_CASE("Custom Build's Build waits and leaves the options as they were",
          "[buildguard]") {
  Running running{.here = true};
  Shell shell(hooks_of(running));
  MenuModel model(Options{}, true);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  const std::vector<std::string> before = model.args();
  auto modal = std::make_unique<CustomBuildModal>(shell, model);
  CustomBuildModal& custom = *modal;
  shell.show(std::move(modal));
  custom.set_text("debuggable log");
  REQUIRE(custom.parsed().has_value());
  REQUIRE(press(custom.controls(), "build"));
  CHECK_FALSE(shell.outcome().has_value());
  // The running build's options aren't the next one's yet.
  CHECK(model.args() == before);
  CHECK(modal_id(shell) == "build-running");
}

TEST_CASE("Custom Build's Build sets the options and builds when none runs",
          "[buildguard]") {
  Running running;
  Shell shell(hooks_of(running));
  MenuModel model(Options{}, true);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  auto modal = std::make_unique<CustomBuildModal>(shell, model);
  CustomBuildModal& custom = *modal;
  shell.show(std::move(modal));
  custom.set_text("debuggable log");
  REQUIRE(press(custom.controls(), "build"));
  CHECK(shell.outcome() == MenuAction::kBuild);
  const std::vector<std::string> args = model.args();
  CHECK(std::ranges::contains(args, std::string("debuggable")));
  CHECK(std::ranges::contains(args, std::string("log")));
}

TEST_CASE("a paused build is still the window's: Resume or Stop it first",
          "[buildguard]") {
  FakeControls controls;
  BuildPage page("android", controls);
  CHECK(page.busy());
  REQUIRE(press(page.controls(), "pause"));
  CHECK(page.state() == RunState::kPaused);
  CHECK(page.busy());
  page.ended(3, 0);
  CHECK_FALSE(page.busy());
}
