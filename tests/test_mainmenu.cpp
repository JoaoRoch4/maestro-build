// SPDX-License-Identifier: BSD-3-Clause

// The main menu's Docs: the Doxygen host started by a press, "Docs
// (running)" while it serves, stopped by the next press; no Docs without a
// host to drive.

#include <PCH.h>

#include "docscontrol.h"
#include "mainmenu.h"
#include "menu_model.h"
#include "options.h"
#include "shell.h"

using maestro::Control;
using maestro::MainMenu;
using maestro::MenuModel;
using maestro::Options;
using maestro::PreviousBuild;
using maestro::Shell;
using maestro::ShellHooks;

namespace {

// The host, counted.
class FakeDocs : public maestro::DocsControl {
 public:
  [[nodiscard]] bool running() const override { return up; }
  std::string open() override {
    up = true;
    calls.emplace_back("open");
    return "maestro doxy: serving";
  }
  std::string close() override {
    up = false;
    calls.emplace_back("close");
    return "maestro doxy: the host stopped";
  }

  bool up = false;
  std::vector<std::string> calls;
};

// A terminal of 80 by 24, no build running.
ShellHooks still_terminal() {
  return {
      .size = [] { return ftxui::Dimensions{.dimx = 80, .dimy = 24}; },
      .now = [] { return std::chrono::steady_clock::time_point{}; },
      .build_running = [] { return false; },
  };
}

// The menu's control with id, as an agent finds it; none when it isn't
// there.
std::optional<Control> control_of(Shell& shell, std::string_view id) {
  for (Control& control : shell.menu().controls()) {
    if (control.id == id) return std::move(control);
  }
  return std::nullopt;
}

}  // namespace

TEST_CASE("Docs: a press starts the host, the next one stops it",
          "[mainmenu]") {
  Shell shell(still_terminal());
  MenuModel model(Options{}, false);
  FakeDocs docs;
  shell.set_menu(
      std::make_unique<MainMenu>(shell, model, PreviousBuild{}, &docs));
  std::optional<Control> item = control_of(shell, "docs");
  REQUIRE(item.has_value());
  CHECK(item->label == "Docs");
  item->press();
  CHECK(docs.calls == std::vector<std::string>{"open"});
  // What the host said, in a message.
  CHECK(shell.modal() != nullptr);
  shell.close_modal();
  item = control_of(shell, "docs");
  REQUIRE(item.has_value());
  CHECK(item->label == "Docs (running)");
  item->press();
  CHECK(docs.calls == std::vector<std::string>{"open", "close"});
  CHECK(control_of(shell, "docs")->label == "Docs");
}

TEST_CASE("Docs: no item without a host to drive", "[mainmenu]") {
  Shell shell(still_terminal());
  MenuModel model(Options{}, false);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  CHECK_FALSE(control_of(shell, "docs").has_value());
  // The rest of the menu is still there.
  CHECK(control_of(shell, "help").has_value());
}
