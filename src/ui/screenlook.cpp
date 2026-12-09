// SPDX-License-Identifier: BSD-3-Clause

#include "screenlook.h"

#include <PCH.h>

namespace maestro {

namespace {

// A piece of a message in its colors: its part's tone (on the terminal's
// background, a named color's 24-bit value; on a shade, the 24-bit tone
// that reads on it), and on the text its kind's weight.
ftxui::Element piece_cell(const LinePiece& piece, LineColor::Kind kind,
                          bool shaded, bool light) {
  ftxui::Element cell = ftxui::text(piece.text);
  if (const PartTones* tones = Palette::tones(piece.part)) {
    const std::optional<Rgb> tone =
        shaded ? std::optional<Rgb>(light ? tones->on_light : tones->on_dark)
               : Palette::rgb_of(tones->on_terminal);
    if (tone) cell |= ftxui::color(ScreenLook::color(*tone));
  }
  if (piece.part != LinePart::kText) return cell;
  const Weight weight = Palette::weight(kind, shaded);
  if (weight.bold) cell |= ftxui::bold;
  if (weight.underline) cell |= ftxui::underlined;
  if (const std::optional<Rgb> tone = Palette::rgb_of(weight.color)) {
    cell |= ftxui::color(ScreenLook::color(*tone));
  }
  return cell;
}

}  // namespace

ftxui::Color ScreenLook::color(Rgb rgb) {
  return ftxui::Color::RGB(rgb.r, rgb.g, rgb.b);
}

ftxui::Element ScreenLook::line(const LinePieces& pieces, LineColor::Kind kind,
                                std::int64_t seconds, std::size_t columns) {
  return ftxui::vbox(rows(pieces, kind, seconds, columns));
}

ftxui::Elements ScreenLook::rows(const LinePieces& pieces,
                                 LineColor::Kind kind, std::int64_t seconds,
                                 std::size_t columns) {
  const std::optional<Rgb> background = heat(seconds);
  const bool light = background && Palette::light(*background);
  ftxui::Elements rows;
  for (const LineRow& row : LineLayout::split(pieces, columns)) {
    ftxui::Elements cells;
    if (row.indented) {
      cells.push_back(ftxui::text(std::string(LineLayout::indent(columns))));
    }
    for (const LinePiece& piece : row.pieces) {
      cells.push_back(piece_cell(piece, kind, background.has_value(), light));
    }
    // The background to the window's edge.
    cells.push_back(ftxui::filler());
    ftxui::Element shown = ftxui::hbox(std::move(cells));
    if (background) shown |= ftxui::bgcolor(color(*background));
    rows.push_back(std::move(shown));
  }
  return rows;
}

ftxui::Decorator ScreenLook::frame(bool focused) {
  const Rgb tone = focused ? kUi.frame_focused : kUi.frame_idle;
  return [tone, focused](ftxui::Element element) {
    return ftxui::window(ftxui::text(""), std::move(element),
                         focused ? ftxui::HEAVY : ftxui::ROUNDED) |
           ftxui::color(color(tone));
  };
}

ftxui::Element ScreenLook::title(std::string_view text) {
  return ftxui::text(std::string(text)) | ftxui::bold |
         ftxui::color(color(kUi.title));
}

ftxui::Element ScreenLook::button(std::string_view label, bool focused,
                                  bool on) {
  const Rgb back = focused ? kUi.button_focus
                   : on    ? kUi.button_on
                           : kUi.button_back;
  ftxui::Element shown = ftxui::text(std::format(" {} ", label)) |
                         ftxui::color(color(kUi.button_text)) |
                         ftxui::bgcolor(color(back));
  return focused ? shown | ftxui::bold : shown;
}

ftxui::Element ScreenLook::floor(std::string_view text) {
  return ftxui::hbox({ftxui::text(std::string(text)), ftxui::filler()}) |
         ftxui::color(color(kUi.floor_text)) |
         ftxui::bgcolor(color(kUi.floor_back));
}

ftxui::Decorator ScreenLook::hint() { return ftxui::color(color(kUi.hint)); }

}  // namespace maestro
