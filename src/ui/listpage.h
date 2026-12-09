// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_LISTPAGE_H
#define MAESTRO_LISTPAGE_H

#include <PCH.h>

#include "page.h"

namespace maestro {

/** One entry of a ListPage: a button. */
struct ListItem {
  std::string id;
  /** What it says, asked at every frame (Build again / Retry changes). */
  std::function<std::string()> label;
  /**
   * How it opens what it opens, as AutorTodo.md tags it ("tab", "modal",
   * "submenu", "exec"); agents read it, the screen doesn't show it.
   */
  std::string kind;
  /** Whether it is on the list now; nullptr: always. */
  std::function<bool()> shown;
  std::function<void()> press;

  /** An item whose label never changes. */
  static ListItem fixed(std::string id, std::string label, std::string kind,
                        std::function<void()> press);
};

/**
 * A vertical list of buttons (the user, 2026-12-06: "cada flecha representa
 * um botão e o próximo botão deve estar embaixo fazendo uma lista"), each
 * as wide as the window, its text in contrast, never an arrow. A touch or a
 * click presses one; the arrows, WASD and Tab move between them, Enter
 * presses. The main menu, the submenus and Help's index are ListPages: a new
 * one only says its items.
 */
class ListPage : public Page {
 public:
  using Page::Page;

  /** The items shown now, as controls. */
  std::vector<Control> controls() override;

  /**
   * WASD as the arrows (w up, a left, s down, d right, either case);
   * nullopt for any other event. Only lists take them: a field of text
   * keeps its letters.
   */
  static std::optional<ftxui::Event> arrow_for(const ftxui::Event& event);

 protected:
  /** The list: called once, when the page is first shown. */
  virtual std::vector<ListItem> items() = 0;

  ftxui::Component make() override;

 private:
  // The items, made once (items()); the buttons point into them.
  std::vector<ListItem>& list();
  // Whether item i is on the list now.
  bool is_shown(std::size_t index);

  std::optional<std::vector<ListItem>> items_;
  int selected_ = 0;
};

/** A list given whole: Cleaner, Exec, Presets. */
class SubMenu : public ListPage {
 public:
  SubMenu(std::string id, std::string title, std::vector<ListItem> items);

 protected:
  std::vector<ListItem> items() override { return std::move(given_); }

 private:
  std::vector<ListItem> given_;
};

}  // namespace maestro

#endif  // MAESTRO_LISTPAGE_H
