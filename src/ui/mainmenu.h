// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MAINMENU_H
#define MAESTRO_MAINMENU_H

#include <PCH.h>

#include "docscontrol.h"
#include "listpage.h"
#include "menu_model.h"

namespace maestro {

class Shell;

/** No build yet. */
struct NoBuild {};
/** The last build ended without errors. */
struct BuildSucceeded {};
/** The last build failed; whether the code changed since. */
struct BuildFailed {
  bool code_changed = false;
};
/** How the last build ended: the states exclude each other. */
using BuildResult = std::variant<NoBuild, BuildSucceeded, BuildFailed>;

/** One choice of a submenu still to come: its id and what it says. */
struct MenuChoice {
  std::string_view id;
  std::string_view label;
};

/** What the main menu's first item needs to know of the last build. */
struct PreviousBuild {
  BuildResult result = NoBuild{};
  /** The build's settings changed since it ran. */
  bool config_changed = false;
};

/**
 * The main menu (the user, 2026-12-06, AutorTodo.md: "Menu principal"):
 * every item of the AutorTodo's list, in its order, each a row of a table
 * (mainmenu.cpp). What works today works from here (Build, Build Config,
 * Exec's Tail and Stop, Help's Usage, Exit); every other item opens a page
 * that says what it will be.
 */
class MainMenu : public ListPage {
 public:
  /** docs: the Doxygen host Docs starts and stops; none: no Docs item. */
  MainMenu(Shell& shell, MenuModel& model, PreviousBuild previous = {},
           DocsControl* docs = nullptr);

  [[nodiscard]] bool closable() const override { return false; }

  /** How the last build ended, when one ends while the menu shows. */
  void set_previous(PreviousBuild previous) { previous_ = previous; }

  /**
   * The first item's label (AutorTodo.md): "Build again" after a build
   * without errors; "Retry" after one that failed when the code changed
   * since; nothing (nullopt: the item hides) without a build, after a
   * failure with the code as it was, or when the settings changed.
   */
  static std::optional<std::string> again_label(const PreviousBuild& previous);

 protected:
  std::vector<ListItem> items() override;

 private:
  // A row of the table of items (mainmenu.cpp).
  struct Row;

  // A row still to come: the page of its kind saying what it will be.
  void open_later(const Row& row);
  // The items that do something today.
  void build();
  void build_config();
  void custom_build();
  void exec();
  void self();
  void options();
  // The Projects tab: the projects beside the current one, a press picks one.
  void projects();
  void docs();
  void snake();
  void help();
  void about();
  // Docs's label now: "Docs (running)" while the host serves.
  [[nodiscard]] std::string docs_label() const;
  // The rest, each a page saying what it will be.
  void later_tab(std::string_view id, std::string_view title,
                 std::string_view later);
  void later_modal(std::string_view id, std::string_view title,
                   std::string_view later);
  void later_submenu(std::string_view id, std::string_view title,
                     std::span<const MenuChoice> choices,
                     std::string_view later);

  Shell& shell_;
  MenuModel& model_;
  PreviousBuild previous_;
  DocsControl* docs_;
};

/**
 * Self (the user, 2026-12-10: "Adicione uma aba e as funçoes do maestro self
 * e integralas no proprio console"): `maestro self`, `self test`, `self
 * proot-fedora` and `self proot-fedora test`, each a button that ends the
 * menu with its MenuAction; the Session runs it in the build's window.
 */
class SelfPage : public ListPage {
 public:
  explicit SelfPage(Shell& shell);

 protected:
  std::vector<ListItem> items() override;

 private:
  Shell& shell_;
};

/**
 * Help (AutorTodo.md: "aba. Atalhos. Usos. Api. Etc. Cada uma abre outra
 * aba."): a list in a tab, each entry opening another tab.
 */
class HelpPage : public ListPage {
 public:
  explicit HelpPage(Shell& shell);

 protected:
  std::vector<ListItem> items() override;

 private:
  Shell& shell_;
};

}  // namespace maestro

#endif  // MAESTRO_MAINMENU_H
