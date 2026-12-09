// SPDX-License-Identifier: BSD-3-Clause

// The keys the interface binds, as values a table can hold at compile time
// (the user, 2026-12-06: "usa static constexpr"). An ftxui::Event holds a
// std::string, so no constexpr table can hold one; press_of() turns an event
// into a KeyPress (an enum or a character, both literal types) once, and
// every keymap after it is a static constexpr std::to_array of Binding (a
// KeyPress and what it does), looked up by lookup().

#ifndef MAESTRO_KEYS_H
#define MAESTRO_KEYS_H

#include <PCH.h>

namespace maestro {

/** The special keys the interface binds (Termux's extra keys have them). */
enum class Key {
  kUp,
  kDown,
  kLeft,
  kRight,
  kPageUp,
  kPageDown,
  kHome,
  kEnd,
  kTab,
  kTabBack, /**< Shift+Tab. */
  kEscape,
  kEnter,
  kCtrlC,
  kCtrlX, /**< Emacs's prefix: C-x o, C-x k... */
};

/** A key as the keymaps name it: a special key or a typed character. */
using KeyPress = std::variant<Key, char>;

/**
 * What an event is as a KeyPress: one of the keys above, or a character of
 * one byte; nullopt for the mouse, the rest of the keys and the characters
 * of more than one byte.
 */
std::optional<KeyPress> press_of(const ftxui::Event& event);

/** The event a KeyPress is, as the terminal would send it. */
ftxui::Event event_of(const KeyPress& press);

/**
 * A key by the name an agent writes (AgentControl::key()): "Up", "Down",
 * "Left", "Right", "PgUp", "PgDn", "Home", "End", "Tab", "S-Tab", "Esc",
 * "Enter", "C-c", "C-x", or one character; nullopt for any other name.
 */
std::optional<KeyPress> press_named(std::string_view name);

/** A key and what it does: one row of a keymap. */
template <typename T>
struct Binding {
  KeyPress key;
  T value;
};

/**
 * What keymap binds press to; nullopt when nothing. A keymap is a static
 * constexpr std::to_array<Binding<T>>({...}) (CLAUDE.md, rule 11).
 */
template <typename T, std::size_t N>
constexpr std::optional<T> lookup(const std::array<Binding<T>, N>& keymap,
                                  const KeyPress& press) {
  const auto found = std::ranges::find(keymap, press, &Binding<T>::key);
  if (found == keymap.end()) return std::nullopt;
  return found->value;
}

}  // namespace maestro

#endif  // MAESTRO_KEYS_H
