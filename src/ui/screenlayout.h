// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SCREENLAYOUT_H
#define MAESTRO_SCREENLAYOUT_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/** How the terminal stands: the phone upright, or lying (and a PC's). */
enum class Orientation { kPortrait, kLandscape };

/** The parts of a frame the Shell made, for a layout to arrange. */
struct ShellFrame {
  /** The menu window: the menu or the submenu on top of it. */
  ftxui::Element menu;
  /** Its title: "maestro", or the submenu's. */
  std::string menu_title;
  /** The tabs' titles. */
  ftxui::Element tab_bar;
  /**
   * The button that closes the menu window (on its top row) or opens it
   * (before the tab bar), as menu_open says.
   */
  ftxui::Element menu_toggle;
  /** The active tab; a hint when none is open. */
  ftxui::Element tab;
  /** The keys, on the last row. */
  ftxui::Element status;
  /** Whether the menu window has the keys (else the tabs). */
  bool menu_focused = true;
  /** Whether the menu window is shown; closed, the tabs take its place. */
  bool menu_open = true;
  /** The menu window's width, in columns (ScreenLayout::menu_width()). */
  int menu_width = 0;
};

/**
 * Where the windows go (the user, 2026-12-06: "as janelas ocupam o terminal
 * como editores de texto no terminal. E tem que se adaptar à rotação do
 * celular! Inclusive a versão horizontal também vai ser a janela na versão de
 * PC"). The Shell asks for_size() at every frame, so turning the phone
 * changes the layout on the next one. In both, the menu is a window on the
 * left, a quarter of the screen wide, that a button closes and opens (the
 * user, 2026-12-10: "Eu quero o menu da lateral sempre ocupando 1/4 da tela
 * na esquerda, com um botão para fechar ele e abrir").
 */
class ScreenLayout : public MaestroBase {
 public:
  ScreenLayout() = default;
  ScreenLayout(const ScreenLayout&) = delete;
  ScreenLayout& operator=(const ScreenLayout&) = delete;
  virtual ~ScreenLayout() = default;

  [[nodiscard]] virtual Orientation orientation() const = 0;
  /** The frame, arranged. */
  [[nodiscard]] virtual ftxui::Element compose(ShellFrame frame) const = 0;

  /**
   * How a terminal of this size stands: landscape when it is at least twice
   * as many columns as rows (a cell is about twice as tall as wide) and wide
   * enough for two windows.
   */
  static Orientation orientation_for(ftxui::Dimensions size);
  /** The layout for this size (one instance of each, never freed). */
  static const ScreenLayout& for_size(ftxui::Dimensions size);
  /** The menu window's width on a terminal this wide: a quarter of it. */
  static constexpr int menu_width(int columns) {
    return std::max(kMinMenuWidth, columns / 4);
  }

  /** The narrowest terminal that shows two windows side by side. */
  static constexpr int kMinLandscapeWidth = 60;
  /** The narrowest menu window: a letter or two of each item and the ◀. */
  static constexpr int kMinMenuWidth = 6;
};

/**
 * Upright: no borders, every column counts; the menu column, a rule, and
 * the tab bar over the tab.
 */
class PortraitLayout final : public ScreenLayout {
 public:
  Orientation orientation() const override { return Orientation::kPortrait; }
  ftxui::Element compose(ShellFrame frame) const override;
};

/**
 * Lying, and a PC's: the menu window and the tabs' window, each in a
 * border; the one with the keys has the heavy one.
 */
class LandscapeLayout final : public ScreenLayout {
 public:
  Orientation orientation() const override { return Orientation::kLandscape; }
  ftxui::Element compose(ShellFrame frame) const override;
};

}  // namespace maestro

#endif  // MAESTRO_SCREENLAYOUT_H
