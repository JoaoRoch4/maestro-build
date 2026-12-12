// SPDX-License-Identifier: BSD-3-Clause

#include "palette.h"

#include <PCH.h>

namespace maestro {

namespace {

// The theme picked: the menu's thread writes it, the build's lines read it.
std::atomic<std::size_t>& chosen_theme() {
  static std::atomic<std::size_t> chosen{0};
  return chosen;
}

}  // namespace

const UiTones& Palette::ui() noexcept {
  return owl::term::print::color::kThemes.at(current_theme());
}

std::size_t current_theme() noexcept {
  return chosen_theme().load(std::memory_order_relaxed);
}

void choose_theme(std::size_t index) noexcept {
  chosen_theme().store(
      index < owl::term::print::color::kThemes.size() ? index : 0,
      std::memory_order_relaxed);
}

}  // namespace maestro
