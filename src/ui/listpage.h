// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_LISTPAGE_H
#define MAESTRO_LISTPAGE_H

#include <PCH.h>

#include "page.h"
#include "scrollpage.h"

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
 * Where a list's view stands: the first row shown, and whether it follows
 * the selection (the keys) or stays where the wheel left it.
 */
struct ListScroll {
  Scroller scroller{/*follow=*/false};
  /** The keys moved last: the view keeps the selected button in sight. */
  bool follow_selection = true;
  /** The rows of the list and of the view, in the last frame. */
  std::size_t rows = 0;
  std::size_t height = 1;
};

/**
 * A vertical list of buttons (the user, 2026-12-06: "cada flecha representa
 * um botão e o próximo botão deve estar embaixo fazendo uma lista"), each
 * as wide as the window, its text in contrast, never an arrow. A touch or a
 * click presses one; the arrows, WASD and Tab move between them, Enter
 * presses. The list scrolls on its own (the user, 2026-12-10: "que ele
 * também tenha um scroll próprio, porque a única coisa que tem scroll hoje é
 * o terminal"): the wheel (a finger's swipe on Termux) moves the view and
 * leaves the selection alone; the keys bring the selected button back into
 * sight. A label too long for the window wraps. The main menu, the submenus
 * and Help's index are ListPages: a new one only says its items.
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

  /** The first row shown, as the last frame drew it. */
  [[nodiscard]] std::size_t scroll_top() const {
    return scroll_.scroller.top(scroll_.rows, scroll_.height);
  }
  /** The view moved by rows (up when negative), as the wheel moves it. */
  void scroll_by(std::ptrdiff_t rows);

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
  ListScroll scroll_;
  // Where the list was drawn: the wheel scrolls it only over it.
  ftxui::Box box_;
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
