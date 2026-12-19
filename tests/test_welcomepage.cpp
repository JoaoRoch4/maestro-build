// SPDX-License-Identifier: BSD-3-Clause

// What `maestro` opens with: the window, the menu on the left, the welcome
// tab beside it, its notes coming in on the first frames.

#include <PCH.h>

#include "mainmenu.h"
#include "menu_model.h"
#include "options.h"
#include "screenlook.h"
#include "shell.h"
#include "welcomepage.h"

using maestro::FrameTime;
using maestro::MainMenu;
using maestro::MenuModel;
using maestro::Options;
using maestro::ScreenLook;
using maestro::Shell;
using maestro::ShellHooks;
using maestro::WelcomePage;
using maestro::Window;

TEST_CASE("The notes come in, then the clock rests", "[welcome]") {
  WelcomePage page;
  const FrameTime::time_point start{};
  CHECK(page.animate(start));
  CHECK(page.notes_shown() == 0);
  CHECK(page.animate(start + WelcomePage::kNotesIn / 2));
  CHECK(page.notes_shown() == WelcomePage::kNotes.size() / 2);
  CHECK_FALSE(page.animate(start + WelcomePage::kNotesIn));
  CHECK(page.notes_shown() == WelcomePage::kNotes.size());
}

TEST_CASE("maestro opens on the menu beside the welcome tab", "[welcome]") {
  auto clock = std::make_shared<FrameTime::time_point>();
  Shell shell(ShellHooks{
      .size = [] { return ftxui::Dimensions{.dimx = 45, .dimy = 40}; },
      .now = [clock] { return *clock; },
      .build_running = [] { return false; },
      .other_run = [] { return false; },
  });
  MenuModel model(Options{}, /*on_pc=*/false);
  shell.set_menu(std::make_unique<MainMenu>(shell, model));
  shell.open(std::make_unique<WelcomePage>());
  shell.apply(maestro::FocusMenu{});
  CHECK(shell.focus() == Window::kMenu);

  ftxui::Screen screen(45, 40);
  ftxui::Render(screen, shell.root()->Render());
  // The clock runs while the notes come in.
  CHECK(shell.clock().wanted());
  *clock += WelcomePage::kNotesIn;
  ftxui::Render(screen, shell.root()->Render());
  CHECK_FALSE(shell.clock().wanted());

  const std::string shown = screen.ToString();
  CHECK(shown.contains("m a e s t r o"));
  CHECK(shown.contains("Build"));
  CHECK(shown.contains("♬"));

  // The welcome's words in the theme's text color, not the window border's
  // grey (the user, 2026-12-12: "clareia o texto apagado da tela de
  // boas-vindas"), and never dim.
  const ftxui::Color text = ScreenLook::color(ScreenLook::ui().text);
  int words = 0;
  for (int y = 0; y < screen.dimy(); ++y) {
    // The row's characters, one per cell, to find where the words start.
    std::string row;
    for (int x = 0; x < screen.dimx(); ++x) {
      row += screen.PixelAt(x, y).character.empty()
                 ? std::string(" ")
                 : screen.PixelAt(x, y).character;
    }
    for (const std::string_view start : {"Exit or", "closes the"}) {
      const std::size_t at = row.find(start);
      if (at == std::string::npos) continue;
      // Columns before it: the bytes, less the extra ones of UTF-8 glyphs.
      int x = 0;
      for (std::size_t byte = 0; byte < at; ++byte) {
        if ((static_cast<unsigned char>(row[byte]) & 0xC0) != 0x80) ++x;
      }
      ++words;
      CHECK(screen.PixelAt(x, y).foreground_color == text);
      CHECK_FALSE(screen.PixelAt(x, y).dim);
    }
  }
  CHECK(words > 0);
}
