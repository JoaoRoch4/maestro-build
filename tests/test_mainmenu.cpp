// SPDX-License-Identifier: BSD-3-Clause

// The main menu's Docs: the Doxygen host started by a press, "Docs
// (running)" while it serves, stopped by the next press; no Docs without a
// host to drive. The menu's look: one white bar, the keys' line that fits.

#include <PCH.h>

#include "docscontrol.h"
#include "mainmenu.h"
#include "menu_model.h"
#include "options.h"
#include "screenlook.h"
#include "shell.h"

using maestro::Control;
using maestro::MainMenu;
using maestro::MenuModel;
using maestro::Options;
using maestro::PreviousBuild;
using maestro::ScreenLook;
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
      .other_run = [] { return false; },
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

TEST_CASE("the keys' line: the long one where it fits, else the short",
          "[mainmenu]") {
  CHECK(Shell::keys_hint(200).contains("other window"));
  // The phone's split window, about 60 columns (2026-12-10).
  CHECK(Shell::keys_hint(60) == "Esc back · C-c exit · C-x o/k/m/←→");
  CHECK(Shell::keys_hint(0) == "Esc back · C-c exit · C-x o/k/m/←→");
}

TEST_CASE("the menu: one picked bar, not another under the pointer",
          "[mainmenu]") {
  Shell shell(still_terminal());
  MenuModel model(Options{}, false);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  ftxui::Component menu = shell.menu().component();
  menu->TakeFocus();
  ftxui::Screen screen(40, 60);
  const auto draw = [&] {
    screen.Clear();
    ftxui::Render(screen, menu->Render());
  };
  // The picked item's bar: the Vulkan tone, the neon label.
  const ftxui::Color picked =
      ScreenLook::color(ScreenLook::ui().menu_pick_back);
  const auto is_picked = [&](int y) {
    return screen.PixelAt(1, y).background_color == picked;
  };
  const auto picked_rows = [&] {
    int rows = 0;
    for (int y = 0; y < screen.dimy(); ++y) {
      if (is_picked(y)) ++rows;
    }
    return rows;
  };
  draw();
  CHECK(picked_rows() == 1);
  // The pointer left over another item (a touch keeps it there).
  int other = -1;
  for (int y = 0, seen = 0; y < screen.dimy(); ++y) {
    if (screen.PixelAt(1, y).character != " " && ++seen == 3) other = y;
  }
  REQUIRE(other > 0);
  ftxui::Mouse mouse;
  mouse.button = ftxui::Mouse::None;
  mouse.motion = ftxui::Mouse::Moved;
  mouse.x = 3;
  mouse.y = other;
  menu->OnEvent(ftxui::Event::Mouse("", mouse));
  draw();
  CHECK(picked_rows() == 1);
  CHECK_FALSE(is_picked(other));
}

// The theme's background under the whole screen (the user, 2026-12-12:
// "desenha o fundo tbm por deixar o do termux buga", "tipo o do
// powershell 7"): no cell shows the terminal's own.
TEST_CASE("the theme's background under every cell", "[mainmenu]") {
  Shell shell(still_terminal());
  MenuModel model(Options{}, false);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  ftxui::Screen screen(80, 24);
  ftxui::Render(screen, shell.root()->Render());
  int bare = 0;
  int back = 0;
  const ftxui::Color theme = ScreenLook::color(ScreenLook::ui().back);
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      const ftxui::Color cell = screen.PixelAt(x, y).background_color;
      if (cell == ftxui::Color()) ++bare;
      if (cell == theme) ++back;
    }
  }
  CHECK(bare == 0);
  // The theme's blue shows, and the bars keep their own colors over it.
  CHECK(back > 0);
  CHECK(back < screen.dimx() * screen.dimy());
}

TEST_CASE("the status line: each key in its color, the words in the hint's",
          "[mainmenu]") {
  ftxui::Screen screen(60, 1);
  ftxui::Render(screen, ScreenLook::keys("Esc back · C-x o other window"));
  const ftxui::Color key = ScreenLook::color(ScreenLook::ui().key);
  const ftxui::Color hint = ScreenLook::color(ScreenLook::ui().hint);
  // "Esc" (0..2) a key, " back" the hint's; "C-x o" a key.
  CHECK(screen.PixelAt(0, 0).foreground_color == key);
  CHECK(screen.PixelAt(4, 0).foreground_color == hint);
  const int chord = 11;  // "Esc back · " is 11 columns
  CHECK(screen.PixelAt(chord, 0).character == "C");
  CHECK(screen.PixelAt(chord + 4, 0).foreground_color == key);  // the o
  CHECK(screen.PixelAt(chord + 6, 0).foreground_color == hint);
}

// The Self tab (the user, 2026-12-10: "Adicione uma aba e as funçoes do
// maestro self e integralas no proprio console"): the menu's Self opens a
// tab whose buttons end the menu with maestro self's actions.
TEST_CASE("Self: a tab whose buttons run maestro self", "[mainmenu]") {
  Shell shell(still_terminal());
  MenuModel model(Options{}, false);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  std::optional<Control> item = control_of(shell, "self");
  REQUIRE(item.has_value());
  CHECK(item->label == "Self");
  item->press();
  maestro::Page* tab = shell.active_tab();
  REQUIRE(tab != nullptr);
  CHECK(tab->id() == "self");
  std::vector<std::string> ids;
  for (const Control& control : tab->controls()) ids.push_back(control.id);
  CHECK(ids == std::vector<std::string>{"self-build", "self-test", "self-proot",
                                        "self-proot-test"});
  for (Control& control : tab->controls()) {
    if (control.id == "self-proot-test") control.press();
  }
  CHECK(shell.outcome() == maestro::MenuAction::kSelfProotTest);
}
