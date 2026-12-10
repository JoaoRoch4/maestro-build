// SPDX-License-Identifier: BSD-3-Clause

#include "listpage.h"

#include <PCH.h>

#include "keys.h"

namespace maestro {

ListItem ListItem::fixed(std::string id, std::string label, std::string kind,
                         std::function<void()> press) {
  return ListItem{
      .id = std::move(id),
      .label = [label = std::move(label)] { return label; },
      .kind = std::move(kind),
      .shown = nullptr,
      .press = std::move(press),
  };
}

std::vector<ListItem>& ListPage::list() {
  if (!items_) items_ = items();
  return *items_;
}

bool ListPage::is_shown(std::size_t index) {
  const ListItem& item = list().at(index);
  return !item.shown || item.shown();
}

std::vector<Control> ListPage::controls() {
  std::vector<Control> controls;
  for (std::size_t i = 0; i < list().size(); ++i) {
    if (!is_shown(i)) continue;
    const ListItem& item = list()[i];
    controls.push_back(Control{
        .id = item.id,
        .label = item.label(),
        .press = item.press,
    });
  }
  return controls;
}

std::optional<ftxui::Event> ListPage::arrow_for(const ftxui::Event& event) {
  // WASD as a table: each letter and the arrow it is; either case.
  static constexpr auto kWasd = std::to_array<Binding<Key>>({
      {'w', Key::kUp},
      {'W', Key::kUp},
      {'a', Key::kLeft},
      {'A', Key::kLeft},
      {'s', Key::kDown},
      {'S', Key::kDown},
      {'d', Key::kRight},
      {'D', Key::kRight},
  });
  const std::optional<KeyPress> press = press_of(event);
  if (!press) return std::nullopt;
  const std::optional<Key> arrow = lookup(kWasd, *press);
  if (!arrow) return std::nullopt;
  return event_of(*arrow);
}

ftxui::Component ListPage::make() {
  ftxui::Components buttons;
  for (std::size_t i = 0; i < list().size(); ++i) {
    ftxui::ButtonOption option;
    // The item's press, looked up at the click: the vector never grows
    // after list() made it, so the index stays good.
    option.on_click = [this, i] {
      std::function<void()> press = list()[i].press;
      if (press) press();
    };
    // A full-width bar in contrast: inverted and bold with the keys on it,
    // a gray bar without (the user: "um botão com o texto escrito em
    // contraste"). Only the selected button: FTXUI's focused is also true
    // under the mouse, and a touch leaves the pointer where it was, so a
    // second item stayed white beside the selected one (2026-12-10).
    option.transform = [this, i](const ftxui::EntryState& state) {
      ftxui::Element label = ftxui::text(" " + list()[i].label() + " ");
      if (state.focused && static_cast<int>(i) == selected_) {
        return label | ftxui::bold | ftxui::inverted | ftxui::xflex;
      }
      return label | ftxui::bgcolor(ftxui::Color::GrayDark) |
             ftxui::color(ftxui::Color::White) | ftxui::xflex;
    };
    ftxui::Component button = ftxui::Button(option);
    buttons.push_back(
        ftxui::Maybe(std::move(button), [this, i] { return is_shown(i); }));
  }
  ftxui::Component column = ftxui::Container::Vertical(buttons, &selected_);

  // One empty row between the buttons, so a finger hits one; the column
  // scrolls (frame) to the selected button when the window is short.
  ftxui::Component view = ftxui::Renderer(column, [this, column] {
    // The selection never rests on a hidden item (Build again hides).
    if (!list().empty() && !is_shown(static_cast<std::size_t>(selected_))) {
      for (std::size_t i = 0; i < list().size(); ++i) {
        if (is_shown(i)) {
          selected_ = static_cast<int>(i);
          break;
        }
      }
    }
    ftxui::Elements rows;
    for (std::size_t i = 0; i < column->ChildCount(); ++i) {
      if (!is_shown(i)) continue;
      if (!rows.empty()) rows.push_back(ftxui::text(""));
      rows.push_back(column->ChildAt(i)->Render());
    }
    return ftxui::vbox(std::move(rows)) | ftxui::vscroll_indicator |
           ftxui::frame | ftxui::flex;
  });
  return view | ftxui::CatchEvent([column](const ftxui::Event& event) {
           auto arrow = arrow_for(event);
           return arrow ? column->OnEvent(*arrow) : false;
         });
}

SubMenu::SubMenu(std::string id, std::string title, std::vector<ListItem> items)
    : ListPage(std::move(id), std::move(title)), given_(std::move(items)) {}

}  // namespace maestro
