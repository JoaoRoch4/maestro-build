// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SCREENLOOK_H
#define MAESTRO_SCREENLOOK_H

#include <PCH.h>

#include "linecolor.h"
#include "messageline.h"
#include "palette.h"

namespace maestro {

/**
 * The Palette's colors on FTXUI's screen: the interface colored as the text
 * is (the user, 2026-12-09: "a gente já criou uma classe que faz o texto ser
 * colorido aí a gente já pode criar outra que faz a interface ser colorida
 * também e isso tudo dentro de uma hierarquia"). Every color 24-bit ("e use
 * truecolor de 24 bits rgb"): the named ones by their kNamedRgb value, the
 * terminal's own text color aside. Unlike TermLook, which draws into a
 * stream and takes its 24-bit colors as templates, FTXUI takes a color at
 * run time: the background follows heat() second by second, no steps.
 */
class ScreenLook : public Palette {
 public:
  /** rgb as FTXUI's color. */
  static ftxui::Color color(Rgb rgb);

  /**
   * A message's rows for a window columns wide (LineLayout::split()), each
   * part in its colors; from a minute on, each row's background by how long
   * the line took, to the window's edge.
   */
  static ftxui::Element line(const LinePieces& pieces, LineColor::Kind kind,
                             std::int64_t seconds, std::size_t columns);

  /** line()'s rows, one element each: a window that scrolls takes them. */
  static ftxui::Elements rows(const LinePieces& pieces, LineColor::Kind kind,
                              std::int64_t seconds, std::size_t columns);

  /** A window's border: the one with the keys in the bright tone. */
  static ftxui::Decorator frame(bool focused);

  /** A window's title. */
  static ftxui::Element title(std::string_view text);

  /**
   * A button's label as the screen shows it: on, a button that holds a
   * state (Lock); focused, the one the keys are on.
   */
  static ftxui::Element button(std::string_view label, bool focused, bool on);

  /** The floor under the build's log: a bar of its own tones. */
  static ftxui::Element floor(std::string_view text);

  /** Hints and the status line. */
  static ftxui::Decorator hint();

  /** A window's title in the layout's own row: on a tone with the keys. */
  static ftxui::Element window_title(std::string_view text, bool focused);

  /** A menu's item, a full-width bar; picked, the one the keys are on. */
  static ftxui::Element menu_item(ftxui::Element label, bool picked);

  /**
   * A tab's title on the tab bar: open, the tab shown; keyed, when its
   * window has the keys too.
   */
  static ftxui::Element tab(std::string_view title, bool open, bool keyed);

  /**
   * The status line (Emacs' echo area): each `·`-separated hint's key in
   * its own color, the words after it in the hint's (`Esc back`: Esc is
   * the key; `C-x o other window`: C-x o is).
   */
  static ftxui::Element keys(std::string_view line);

  /** The lines between the parts (separators). */
  static ftxui::Decorator rule();
};

}  // namespace maestro

#endif  // MAESTRO_SCREENLOOK_H
