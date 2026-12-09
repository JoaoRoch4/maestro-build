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
  /** The tabs' titles (in portrait, Menu first). */
  ftxui::Element tab_bar;
  /** The active tab; a hint when none is open. */
  ftxui::Element tab;
  /** The keys, on the last row. */
  ftxui::Element status;
  /** Whether the menu window has the keys (else the tabs). */
  bool menu_focused = true;
};

/**
 * Where the windows go (the user, 2026-12-06: "as janelas ocupam o terminal
 * como editores de texto no terminal. E tem que se adaptar à rotação do
 * celular! Inclusive a versão horizontal também vai ser a janela na versão de
 * PC"). The Shell asks for_size() at every frame, so turning the phone
 * changes the layout on the next one.
 */
class ScreenLayout : public MaestroBase {
 public:
  ScreenLayout() = default;
  ScreenLayout(const ScreenLayout&) = delete;
  ScreenLayout& operator=(const ScreenLayout&) = delete;
  virtual ~ScreenLayout() = default;

  [[nodiscard]] virtual Orientation orientation() const = 0;
  /**
   * Whether the menu is a tab among the others (one window: portrait) or a
   * window of its own beside them (landscape).
   */
  [[nodiscard]] virtual bool menu_is_tab() const = 0;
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

  /** The narrowest terminal that shows two windows side by side. */
  static constexpr int kMinLandscapeWidth = 60;
};

/** Upright: one window, the menu a tab; the tab bar on top. */
class PortraitLayout final : public ScreenLayout {
 public:
  Orientation orientation() const override { return Orientation::kPortrait; }
  bool menu_is_tab() const override { return true; }
  ftxui::Element compose(ShellFrame frame) const override;
};

/**
 * Lying, and a PC's: the menu window on the left, the tabs' window on the
 * right; the one with the keys has the heavy border.
 */
class LandscapeLayout final : public ScreenLayout {
 public:
  /** The menu window's width, in columns. */
  static constexpr int kMenuWidth = 28;

  Orientation orientation() const override { return Orientation::kLandscape; }
  bool menu_is_tab() const override { return false; }
  ftxui::Element compose(ShellFrame frame) const override;
};

}  // namespace maestro

#endif  // MAESTRO_SCREENLAYOUT_H
