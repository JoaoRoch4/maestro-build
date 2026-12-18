// SPDX-License-Identifier: BSD-3-Clause

// The themes (the user, 2026-12-12: "faz essa lista e possa ser possivel
// mudar de tema em runtime", "faz um igual do ubuntu"): owl's list in the
// Options tab, picked while maestro runs, remembered in maestro.yaml, and
// drawn by the screen and by the build's lines alike.

#include <PCH.h>

#include "mainmenu.h"
#include "menu_model.h"
#include "messageline.h"
#include "options.h"
#include "optionspage.h"
#include "palette.h"
#include "screenlook.h"
#include "settings.h"
#include "shell.h"

using maestro::LinePart;
using maestro::LinePieces;
using maestro::MessageLine;
using maestro::ScreenLook;
using maestro::TermLook;
namespace color = owl::term::print::color;

namespace {

// The default theme back when a test is done with it.
class ThemeKept {
 public:
  ThemeKept() = default;
  ~ThemeKept() { maestro::choose_theme(0); }
  ThemeKept(const ThemeKept&) = delete;
  ThemeKept& operator=(const ThemeKept&) = delete;
};

// A plain line of "abc" that took seconds, drawn 12 columns wide.
std::string line_at(std::int64_t seconds) {
  std::ostringstream out;
  out << termcolor::colorize;
  MessageLine<TermLook>(LinePieces{{.part = LinePart::kNumber, .text = "#1"}},
                        maestro::LineColor::Kind::kPlain, seconds)
      .draw(out, 12);
  return out.str();
}

std::string escape(maestro::Paint paint) {
  std::ostringstream out;
  out << termcolor::colorize << paint;
  return out.str();
}

maestro::ShellHooks still_terminal() {
  return {
      .size = [] { return ftxui::Dimensions{.dimx = 80, .dimy = 24}; },
      .now = [] { return std::chrono::steady_clock::time_point{}; },
      .build_running = [] { return false; },
      .other_run = [] { return false; },
  };
}

}  // namespace

TEST_CASE("the themes: the default, then picked while maestro runs",
          "[themes]") {
  const ThemeKept kept;
  CHECK(maestro::current_theme() == 0);
  CHECK(ScreenLook::ui().id == "ashes");
  CHECK(line_at(0).starts_with(escape(maestro::kPaper<0x26, 0x1b, 0x3a>)));

  maestro::choose_theme(color::theme_index("ubuntu"));
  CHECK(ScreenLook::ui().name == "Ubuntu");
  CHECK(line_at(0).starts_with(escape(maestro::kPaper<0x30, 0x0a, 0x24>)));

  maestro::choose_theme(color::theme_index("powershell"));
  CHECK(line_at(0).starts_with(escape(maestro::kPaper<0x01, 0x24, 0x56>)));

  // Termux's: the terminal's own background, the named colors, no band.
  maestro::choose_theme(color::theme_index("termux"));
  CHECK(line_at(0) ==
        escape(termcolor::magenta) + "#1" + escape(termcolor::reset) + "\n");

  // Past a minute the background is the time's, whatever the theme.
  CHECK(
      line_at(60).starts_with(escape(termcolor::on_color<58, 102, 72, char>)));

  // An index past the list is the default.
  maestro::choose_theme(99);
  CHECK(maestro::current_theme() == 0);
}

TEST_CASE("the screen in the theme: Ubuntu's aubergine, Termux's none",
          "[themes]") {
  const ThemeKept kept;
  maestro::Shell shell(still_terminal());
  maestro::MenuModel model(maestro::Options{}, false);
  shell.set_menu(std::make_unique<maestro::MainMenu>(shell, model));
  const auto cells_in = [&shell](ftxui::Color back) {
    ftxui::Screen screen(80, 24);
    ftxui::Render(screen, shell.root()->Render());
    int count = 0;
    for (int y = 0; y < screen.dimy(); ++y) {
      for (int x = 0; x < screen.dimx(); ++x) {
        if (screen.PixelAt(x, y).background_color == back) ++count;
      }
    }
    return count;
  };
  maestro::choose_theme(color::theme_index("ubuntu"));
  CHECK(cells_in(ScreenLook::color(ScreenLook::ui().back)) > 0);
  CHECK(cells_in(ftxui::Color()) == 0);
  maestro::choose_theme(color::theme_index("termux"));
  CHECK(cells_in(ftxui::Color()) > 0);
}

TEST_CASE("Options: each theme a button, the pick drawn and remembered",
          "[themes]") {
  const ThemeKept kept;
  const std::filesystem::path folder =
      std::filesystem::temp_directory_path() / "maestro-test-themes";
  std::filesystem::remove_all(folder);
  const std::filesystem::path file = folder / "maestro" / "maestro.yaml";
  maestro::OptionsPage page(file);
  std::vector<maestro::Control> controls = page.controls();
  REQUIRE(controls.size() == color::kThemes.size());
  CHECK(controls.front().label.contains("Vulkanic Ashes"));
  CHECK(controls.front().label.contains("✓"));

  const auto ubuntu = std::ranges::find(controls, std::string("theme-ubuntu"),
                                        &maestro::Control::id);
  REQUIRE(ubuntu != controls.end());
  CHECK_FALSE(ubuntu->label.contains("✓"));
  ubuntu->press();
  CHECK(maestro::current_theme() == color::theme_index("ubuntu"));
  const auto saved = maestro::load_config(file);
  REQUIRE(saved.has_value());
  CHECK(saved->theme == "ubuntu");
  // The mark moves to the pick.
  controls = page.controls();
  CHECK(controls[color::theme_index("ubuntu")].label.contains("✓"));
  CHECK_FALSE(controls.front().label.contains("✓"));

  // maestro starts in the theme its file names; an unknown one is the
  // default.
  maestro::choose_theme(0);
  maestro::load_theme(file);
  CHECK(maestro::current_theme() == color::theme_index("ubuntu"));
  maestro::Config config = *saved;
  config.theme = "nope";
  REQUIRE_FALSE(maestro::save_config(file, config).has_value());
  maestro::load_theme(file);
  CHECK(maestro::current_theme() == 0);
  std::filesystem::remove_all(folder);
}
