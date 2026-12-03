// SPDX-License-Identifier: BSD-3-Clause

// What the menu shows and changes, without a terminal: one entry per option
// it offers, the command line they make and what's wrong with it.

#ifndef MAESTRO_MENU_MODEL_H
#define MAESTRO_MENU_MODEL_H

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "options.h"

namespace maestro {

struct MenuEntry {
  const OptionSpec* spec = nullptr;
  bool checked = false; /**< A flag on. */
  std::string value;    /**< An option with a value: empty for none. */
  /**
   * Not ported yet (OptionSpec::stage): shown, but it can only be turned
   * off.
   */
  bool enabled = true;

  /** "-x max-optimization", and for one not ported yet its stage. */
  std::string label() const;
};

/** The actions besides building, each a button that runs at once. */
enum class MenuAction { kBuild, kTail, kStop, kUsage, kQuit };

class MenuModel {
 public:
  /**
   * The options the menu offers, in the table's order (not -h, -e, -T, -K,
   * which are buttons, nor what compiles buildApk.py itself), set as
   * start has them.
   */
  MenuModel(const Options& start, bool on_pc);

  /** Stable: the view holds pointers into them. */
  std::vector<MenuEntry>& entries() { return entries_; }
  const std::vector<MenuEntry>& entries() const { return entries_; }

  /**
   * Turns entry i on or off; false (and nothing changes) when it is one
   * not ported yet and off.
   */
  bool toggle(std::size_t index);

  /**
   * The options as the entries set them (a value with blanks around is
   * trimmed).
   */
  Options options() const;
  /** Them as this program's words, for the settings and the run. */
  std::vector<std::string> args() const;
  /** "maestro max log", as a shell would take it. */
  std::string command_line() const;
  /**
   * Why they can't run: cli.py's rule they break, a value that doesn't
   * parse, or an option not ported yet; nullopt when they can.
   */
  std::optional<std::string> problem() const;

  /**
   * The arguments an action runs with: the entries' for kBuild, the
   * action's word for the others (nullopt for kQuit).
   */
  std::optional<std::vector<std::string>> args_for(MenuAction action) const;

 private:
  std::vector<MenuEntry> entries_;
  bool on_pc_;
};

}  // namespace maestro

#endif  // MAESTRO_MENU_MODEL_H
