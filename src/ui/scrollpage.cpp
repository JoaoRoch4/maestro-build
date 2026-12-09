// SPDX-License-Identifier: BSD-3-Clause

#include "scrollpage.h"

#include <PCH.h>

#include "keys.h"
#include "overloaded.h"

namespace maestro {

namespace {

// The highest first line: the last height lines shown.
std::size_t last_top(std::size_t count, std::size_t height) {
  return count > height ? count - height : 0;
}

// The wheel moves by this many lines.
static constexpr std::ptrdiff_t kWheelLines = 3;

}  // namespace

std::size_t Scroller::top(std::size_t count, std::size_t height) const {
  if (following_) return last_top(count, height);
  return std::min(top_, last_top(count, height));
}

void Scroller::by(std::ptrdiff_t lines, std::size_t count, std::size_t height) {
  const auto from = static_cast<std::ptrdiff_t>(top(count, height));
  const auto limit = static_cast<std::ptrdiff_t>(last_top(count, height));
  const std::ptrdiff_t to = std::clamp(from + lines, std::ptrdiff_t{0}, limit);
  top_ = static_cast<std::size_t>(to);
  following_ = to >= limit;
}

void Scroller::home() {
  top_ = 0;
  following_ = false;
}

void Scroller::end() { following_ = true; }

void Scroller::apply(const ScrollCommand& command, std::size_t count,
                     std::size_t height) {
  const auto view = static_cast<std::ptrdiff_t>(height);
  std::visit(Overloaded{
                 [&](const ScrollLines& move) { by(move.lines, count, height); },
                 [&](const ScrollPages& move) {
                   by(move.pages * view, count, height);
                 },
                 [this](const ScrollHome&) { home(); },
                 [this](const ScrollEnd&) { end(); },
             },
             command);
}

ScrollPage::ScrollPage(std::string id, std::string title, bool follow)
    : Page(std::move(id), std::move(title)), scroller_(follow) {}

ftxui::Element ScrollPage::line(const std::string& text) const {
  return ftxui::text(text);
}

std::size_t ScrollPage::height() const {
  const int rows = box_.y_max - box_.y_min + 1;
  return rows > 0 ? static_cast<std::size_t>(rows) : 1;
}

std::optional<ScrollCommand> ScrollPage::command_for(ftxui::Event event) {
  // The wheel (a finger's swipe on Termux) is a mouse event, which == can't
  // match: its button says the way.
  if (event.is_mouse()) {
    switch (event.mouse().button) {
      case ftxui::Mouse::WheelUp:
        return ScrollLines{-kWheelLines};
      case ftxui::Mouse::WheelDown:
        return ScrollLines{kWheelLines};
      default:
        return std::nullopt;
    }
  }
  // The keys, as a table: each key and the command it is.
  static constexpr auto kKeys = std::to_array<Binding<ScrollCommand>>({
      {Key::kUp, ScrollLines{-1}},
      {Key::kDown, ScrollLines{1}},
      {Key::kPageUp, ScrollPages{-1}},
      {Key::kPageDown, ScrollPages{1}},
      {Key::kHome, ScrollHome{}},
      {Key::kEnd, ScrollEnd{}},
  });
  const std::optional<KeyPress> press = press_of(event);
  if (!press) return std::nullopt;
  return lookup(kKeys, *press);
}

void ScrollPage::scroll(const ScrollCommand& command, std::size_t height) {
  scroller_.apply(command, lines().size(), height);
}

ftxui::Component ScrollPage::make() {
  // Focusable (the Renderer that takes whether it is focused), so the keys
  // reach it; only the lines that fit are drawn, from the scroller's top.
  ftxui::Component view = ftxui::Renderer([this](bool focused) {
    const std::vector<std::string> all = lines();
    const std::size_t shown = height();
    const std::size_t first = scroller_.top(all.size(), shown);
    const std::size_t last = std::min(all.size(), first + shown);
    ftxui::Elements rows;
    for (std::size_t i = first; i < last; ++i) rows.push_back(line(all[i]));
    ftxui::Element body =
        ftxui::vbox(std::move(rows)) | ftxui::flex | ftxui::reflect(box_);
    // Where the view stands, when it isn't at the end of a long text.
    if (all.size() > shown && !scroller_.following()) {
      body = ftxui::vbox({
          body,
          ftxui::text(
              std::format("lines {}-{} of {}", first + 1, last, all.size())) |
              ftxui::dim | ftxui::align_right,
      });
    }
    return focused ? body : body | ftxui::dim;
  });
  view |= ftxui::CatchEvent([this](const ftxui::Event& event) {
    auto command = command_for(event);
    if (command) scroll(*command, height());
    return command.has_value();
  });
  ftxui::Component buttons = footer();
  if (!buttons) return view;
  return ftxui::Container::Vertical({view, buttons});
}

TextPage::TextPage(std::string id, std::string title,
                   std::vector<std::string> text)
    : ScrollPage(std::move(id), std::move(title), /*follow=*/false),
      text_(std::move(text)) {}

ftxui::Element TextPage::line(const std::string& text) const {
  return ftxui::paragraph(text);
}

LogPage::LogPage(std::string id, std::string title, LogActions actions)
    : ScrollPage(std::move(id), std::move(title), /*follow=*/true),
      actions_(std::move(actions)) {}

void LogPage::append(std::string line) { lines_.push_back(std::move(line)); }

std::vector<Control> LogPage::controls() {
  std::vector<Control> controls;
  if (actions_.cancel) {
    controls.push_back(
        Control{.id = "cancel", .label = "Cancel", .press = actions_.cancel});
  }
  if (actions_.redo && actions_.files_changed && actions_.files_changed()) {
    controls.push_back(
        Control{.id = "redo", .label = "Redo", .press = actions_.redo});
  }
  return controls;
}

ftxui::Component LogPage::footer() {
  ftxui::Components buttons;
  if (actions_.cancel) {
    buttons.push_back(ftxui::Button("Cancel", actions_.cancel,
                                    ftxui::ButtonOption::Border()));
  }
  if (actions_.redo) {
    ftxui::Component redo =
        ftxui::Button("Redo", actions_.redo, ftxui::ButtonOption::Border());
    buttons.push_back(ftxui::Maybe(redo, [this] {
      return actions_.files_changed && actions_.files_changed();
    }));
  }
  if (buttons.empty()) return nullptr;
  return ftxui::Container::Horizontal(buttons);
}

}  // namespace maestro
