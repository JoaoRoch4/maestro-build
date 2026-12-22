// SPDX-License-Identifier: BSD-3-Clause

// What the menu shows and changes, without a terminal: one entry per option
// it offers, the command line they make and what's wrong with it.

#ifndef MAESTRO_MENU_MODEL_H
#define MAESTRO_MENU_MODEL_H

#include <PCH.h>

#include "attributes.h"
#include "librarycontrol.h"
#include "maestrobase.h"
#include "options.h"

namespace maestro {

struct MenuEntry {
  const OptionSpec* spec = nullptr;
  bool checked = false; /**< A flag on. */
  std::string value;    /**< An option with a value: empty for none. */
  /** "-x max-optimization". */
  std::string label() const;
};

/**
 * The actions besides building, each a button that runs at once; the
 * kSelf… are the Self tab's (`maestro self`, with test, proot-fedora or
 * both).
 */
enum class MenuAction {
  kBuild,
  kTail,
  kStop,
  kUsage,
  kAgain,
  kSelf,
  kSelfTest,
  kSelfProot,
  kSelfProotTest,
  kWindow, /**< The window of the build that runs (`maestro window`). */
  kQuit
};

class MenuModel : public MaestroBase {
 public:
  /**
   * The build's options, in the table's order, set as start has them (tail,
   * stop and usage are words: buttons).
   */
  MenuModel(const Options& start, bool on_pc);

  /** Stable: the view holds pointers into them. */
  std::vector<MenuEntry>& entries() { return entries_; }
  [[nodiscard]] const std::vector<MenuEntry>& entries() const
      MAESTRO_LIFETIMEBOUND {
    return entries_;
  }

  /** Turns entry i on or off. */
  void toggle(std::size_t index);

  /** Every entry as options set it; what they don't name, cleared. */
  void apply(const Options& options);

  /**
   * What the Projects tab compiles owl-stl and vkl with, outliving the
   * model; null (the default, the tests'): it only lists them.
   */
  void set_libraries(LibraryControl* libraries) { libraries_ = libraries; }
  [[nodiscard]] LibraryControl* libraries() const { return libraries_; }

  /** Whether maestro runs on a PC (its options differ). */
  [[nodiscard]] bool on_pc() const { return on_pc_; }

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
   * Why they can't run: the rule they break or a value that doesn't parse;
   * nullopt when they can.
   */
  [[nodiscard]] std::optional<std::string> problem() const;

  /**
   * The arguments an action runs with: the entries' for kBuild, the
   * action's words for the others (kAgain's is `again`: the last build's
   * words; kSelfTest's `self test`), nullopt for kQuit.
   */
  std::optional<std::vector<std::string>> args_for(MenuAction action) const;

 private:
  std::vector<MenuEntry> entries_;
  bool on_pc_;
  LibraryControl* libraries_ = nullptr;
};

}  // namespace maestro

#endif  // MAESTRO_MENU_MODEL_H
