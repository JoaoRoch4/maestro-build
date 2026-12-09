// SPDX-License-Identifier: BSD-3-Clause

#include "keys.h"

#include <PCH.h>

namespace maestro {

namespace {

// A Key and the event it is.
struct KeyEvent {
  Key key;
  ftxui::Event event;
};

// Each Key and its event. The one table that can't be constexpr: an
// ftxui::Event holds a std::string. Built once, on the first call.
const auto& key_events() {
  static const auto kEvents = std::to_array<KeyEvent>({
      {Key::kUp, ftxui::Event::ArrowUp},
      {Key::kDown, ftxui::Event::ArrowDown},
      {Key::kLeft, ftxui::Event::ArrowLeft},
      {Key::kRight, ftxui::Event::ArrowRight},
      {Key::kPageUp, ftxui::Event::PageUp},
      {Key::kPageDown, ftxui::Event::PageDown},
      {Key::kHome, ftxui::Event::Home},
      {Key::kEnd, ftxui::Event::End},
      {Key::kTab, ftxui::Event::Tab},
      {Key::kTabBack, ftxui::Event::TabReverse},
      {Key::kEscape, ftxui::Event::Escape},
      {Key::kEnter, ftxui::Event::Return},
      {Key::kCtrlC, ftxui::Event::CtrlC},
      {Key::kCtrlX, ftxui::Event::CtrlX},
  });
  return kEvents;
}

// A key's name, as agents write it.
struct KeyName {
  std::string_view name;
  Key key;
};

static constexpr auto kKeyNames = std::to_array<KeyName>({
    {"Up", Key::kUp},
    {"Down", Key::kDown},
    {"Left", Key::kLeft},
    {"Right", Key::kRight},
    {"PgUp", Key::kPageUp},
    {"PgDn", Key::kPageDown},
    {"Home", Key::kHome},
    {"End", Key::kEnd},
    {"Tab", Key::kTab},
    {"S-Tab", Key::kTabBack},
    {"Esc", Key::kEscape},
    {"Enter", Key::kEnter},
    {"C-c", Key::kCtrlC},
    {"C-x", Key::kCtrlX},
});

}  // namespace

std::optional<KeyPress> press_of(const ftxui::Event& event) {
  if (event.is_character()) {
    const std::string typed = event.character();
    if (typed.size() != 1) return std::nullopt;
    return KeyPress{typed[0]};
  }
  const auto& events = key_events();
  const auto found = std::ranges::find(events, event, &KeyEvent::event);
  if (found == events.end()) return std::nullopt;
  return KeyPress{found->key};
}

ftxui::Event event_of(const KeyPress& press) {
  if (const char* letter = std::get_if<char>(&press)) {
    return ftxui::Event::Character(*letter);
  }
  const auto& events = key_events();
  const auto found =
      std::ranges::find(events, std::get<Key>(press), &KeyEvent::key);
  // Every Key is in the table; Escape only keeps the compiler content.
  return found != events.end() ? found->event : ftxui::Event::Escape;
}

std::optional<KeyPress> press_named(std::string_view name) {
  const auto found = std::ranges::find(kKeyNames, name, &KeyName::name);
  if (found != kKeyNames.end()) return KeyPress{found->key};
  if (name.size() == 1) return KeyPress{name.front()};
  return std::nullopt;
}

}  // namespace maestro
