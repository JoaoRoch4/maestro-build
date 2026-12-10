// SPDX-License-Identifier: BSD-3-Clause

#include "listpage.h"

#include <PCH.h>

#include "keys.h"

namespace maestro {

namespace {

// The wheel moves a list by this many rows.
static constexpr std::ptrdiff_t kListWheelRows = 3;

// FTXUI's frame, with the first row from a ListScroll: following the
// selection, it scrolls only as far as the selected button needs (frame
// centers it); after the wheel, it stays where the wheel left it.
class ListFrame : public ftxui::Node {
 public:
  ListFrame(ftxui::Element child, ListScroll& scroll)
      : Node({std::move(child)}), scroll_(scroll) {}

  void SetBox(ftxui::Box box) override {
    Node::SetBox(box);
    const int rows = std::max(requirement_.min_y, 1);
    const int height = std::max(box.y_max - box.y_min + 1, 1);
    scroll_.rows = static_cast<std::size_t>(rows);
    scroll_.height = static_cast<std::size_t>(height);
    const ftxui::Requirement::Focused& selected = requirement_.focused;
    if (scroll_.follow_selection && selected.enabled) {
      // The selected button's rows, and the least move that shows them.
      const auto top = static_cast<int>(
          scroll_.scroller.top(scroll_.rows, scroll_.height));
      int to = top;
      if (selected.box.y_max >= top + height) {
        to = selected.box.y_max - height + 1;
      }
      if (selected.box.y_min < to) to = selected.box.y_min;
      scroll_.scroller.by(to - top, scroll_.rows, scroll_.height);
    }
    const auto top =
        static_cast<int>(scroll_.scroller.top(scroll_.rows, scroll_.height));
    ftxui::Box inner = box;
    inner.y_min = box.y_min - top;
    inner.y_max = inner.y_min + std::max(rows, height) - 1;
    children_[0]->SetBox(inner);
  }

  void Render(ftxui::Screen& screen) override {
    // Only the view's rows are drawn, and only they take a touch (reflect
    // keeps the part inside the stencil).
    const ftxui::Box outside = screen.stencil;
    screen.stencil = ftxui::Box::Intersection(box_, outside);
    children_[0]->Render(screen);
    screen.stencil = outside;
  }

 private:
  ListScroll& scroll_;
};

}  // namespace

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
      // Wrapped at the words when the window is narrow (a quarter of a
      // phone's width).
      ftxui::Element label = ftxui::hbox({
          ftxui::text(" "),
          ftxui::paragraph(list()[i].label()) | ftxui::xflex,
      });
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
  // scrolls (ListFrame) when the window is short.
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
    ftxui::Element list = ftxui::vbox(std::move(rows));
    // The scroll bar only when the list doesn't fit.
    if (scroll_.rows > scroll_.height) list |= ftxui::vscroll_indicator;
    return std::make_shared<ListFrame>(std::move(list), scroll_) |
           ftxui::reflect(box_) | ftxui::flex;
  });
  return view | ftxui::CatchEvent([this, column](ftxui::Event event) {
           if (event.is_mouse()) {
             // The wheel over the list scrolls it; the selection stays.
             const ftxui::Mouse& mouse = event.mouse();
             const bool wheel = mouse.button == ftxui::Mouse::WheelUp ||
                                mouse.button == ftxui::Mouse::WheelDown;
             if (!wheel || !box_.Contain(mouse.x, mouse.y)) return false;
             scroll_by(mouse.button == ftxui::Mouse::WheelUp
                           ? -kListWheelRows
                           : kListWheelRows);
             return true;
           }
           // A key: the view follows the selection again.
           scroll_.follow_selection = true;
           auto arrow = arrow_for(event);
           return arrow ? column->OnEvent(*arrow) : false;
         });
}

void ListPage::scroll_by(std::ptrdiff_t rows) {
  scroll_.follow_selection = false;
  scroll_.scroller.by(rows, scroll_.rows, scroll_.height);
}

SubMenu::SubMenu(std::string id, std::string title, std::vector<ListItem> items)
    : ListPage(std::move(id), std::move(title)), given_(std::move(items)) {}

}  // namespace maestro
