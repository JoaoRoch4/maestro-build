// SPDX-License-Identifier: BSD-3-Clause

#include "messageline.h"

#include <PCH.h>

namespace maestro {

// owl's TermLook over maestro's palette: its color tables are made here,
// once, from BuildPalette's constants.
void TermLook::put(std::ostream& out, LinePart part, LineColor::Kind kind,
                   std::int64_t seconds) {
  owl::term::print::TermLook<BuildPalette>::put(
      out, part, {.kind = kind, .seconds = seconds, .theme = current_theme()});
}

void TermLook::end(std::ostream& out) {
  owl::term::print::TermLook<BuildPalette>::end(out);
}

void TermLook::lead(std::ostream& out, LineColor::Kind kind,
                    std::int64_t seconds, std::size_t n) {
  owl::term::print::TermLook<BuildPalette>::lead(
      out, {.kind = kind, .seconds = seconds, .theme = current_theme()}, n);
}

void TermLook::trail(std::ostream& out, LineColor::Kind kind,
                     std::int64_t seconds, std::size_t n) {
  owl::term::print::TermLook<BuildPalette>::trail(
      out, {.kind = kind, .seconds = seconds, .theme = current_theme()}, n);
}

}  // namespace maestro
