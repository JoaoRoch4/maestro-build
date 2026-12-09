// SPDX-License-Identifier: BSD-3-Clause

// The Palette's colors in a window: a message's rows drawn by ScreenLook on
// an FTXUI screen, every color 24-bit, and the interface's tones.

#include <PCH.h>

#include "messageline.h"
#include "screenlook.h"

using maestro::LinePart;
using maestro::LinePieces;
using maestro::Named;
using maestro::Palette;
using maestro::Rgb;
using maestro::ScreenLook;
using Kind = maestro::LineColor::Kind;

namespace {

LinePieces sample() {
  return {{.part = LinePart::kNumber, .text = "#1"},
          {.part = LinePart::kSpace, .text = " "},
          {.part = LinePart::kText, .text = "abcdefghijklmnopqrstuvwxyz"}};
}

// element drawn on a screen width wide and height high.
ftxui::Screen drawn(const ftxui::Element& element, int width, int height) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width),
                                      ftxui::Dimension::Fixed(height));
  ftxui::Render(screen, element);
  return screen;
}

// The screen's row y, its characters.
std::string row_of(const ftxui::Screen& screen, int y) {
  std::string row;
  for (int x = 0; x < screen.dimx(); ++x) {
    const std::string& cell = screen.CellAt(x, y).character;
    row += cell.empty() ? " " : cell;
  }
  return row;
}

ftxui::Color rgb(Rgb color) { return ScreenLook::color(color); }

}  // namespace

TEST_CASE("a named color has its 24-bit value in the window", "[screenlook]") {
  // The window draws every color as truecolor (the user, 2026-12-09: "e use
  // truecolor de 24 bits rgb"), the named ones too.
  for (const auto& [named, value] : Palette::kNamedRgb) {
    CHECK(ScreenLook::rgb_of(named) == value);
  }
  CHECK(ScreenLook::color({.r = 1, .g = 2, .b = 3}) ==
        ftxui::Color::RGB(1, 2, 3));
}

TEST_CASE("a message's rows in a window, behind the indent", "[screenlook]") {
  const ftxui::Screen screen =
      drawn(ScreenLook::line(sample(), Kind::kPlain, 0, 12), 12, 4);
  CHECK(row_of(screen, 0) == "#1 abcdefgh ");
  CHECK(row_of(screen, 1) == "    ijklmno ");
  CHECK(row_of(screen, 3) == "    wxyz    ");
}

TEST_CASE("each part in its 24-bit color, the text in its kind's",
          "[screenlook]") {
  const ftxui::Screen screen =
      drawn(ScreenLook::line(sample(), Kind::kError, 0, 40), 40, 1);
  // Under a minute: the terminal's background, the number magenta's value.
  CHECK(screen.CellAt(0, 0).foreground_color ==
        rgb(*ScreenLook::rgb_of(Named::kMagenta)));
  CHECK(screen.CellAt(0, 0).background_color == ftxui::Color::Default);
  // An error: bold and red.
  CHECK(screen.CellAt(3, 0).foreground_color ==
        rgb(*ScreenLook::rgb_of(Named::kRed)));
  CHECK(screen.CellAt(3, 0).bold);
}

TEST_CASE("from a minute on, the whole row's background by the time",
          "[screenlook]") {
  const ftxui::Screen screen =
      drawn(ScreenLook::line(sample(), Kind::kPlain, 300, 40), 40, 1);
  const ftxui::Color wine = rgb(*Palette::heat(300));
  CHECK(screen.CellAt(0, 0).background_color == wine);
  // To the window's edge, not only under the text.
  CHECK(screen.CellAt(39, 0).background_color == wine);
  // The number in its color on a dark shade.
  CHECK(screen.CellAt(0, 0).foreground_color ==
        rgb(Palette::tones(LinePart::kNumber)->on_dark));
  // No steps, as termcolor's (TermLook::kShadeStep): each moment its own.
  const ftxui::Screen later =
      drawn(ScreenLook::line(sample(), Kind::kPlain, 310, 40), 40, 1);
  CHECK(*Palette::heat(310) != *Palette::heat(300));
  CHECK(later.CellAt(0, 0).background_color == rgb(*Palette::heat(310)));
}

TEST_CASE("the terminal's own text color stays its own", "[screenlook]") {
  CHECK_FALSE(ScreenLook::rgb_of(Named::kDefault).has_value());
  const ftxui::Screen screen =
      drawn(ScreenLook::line(sample(), Kind::kPlain, 0, 40), 40, 1);
  CHECK(screen.CellAt(3, 0).foreground_color == ftxui::Color::Default);
}
