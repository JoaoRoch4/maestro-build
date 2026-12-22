// SPDX-License-Identifier: BSD-3-Clause

// The interface's windows and tabs, as Emacs keeps them (the user,
// 2026-12-06, AutorTodo.md: "sistema de janelas e abas estilo emacs"): a
// menu window whose submenus stack on the main menu, a window of tabs, and
// modals over both; a ScreenLayout puts the windows where the terminal's
// shape allows. The keys:
//
//   arrows, WASD (lists), Tab, Shift+Tab   move; Enter or a touch presses
//   Esc                                    back: a modal, a submenu, the menu
//   Ctrl+C                                 Exit's modal (never ends at once)
//   C-x o / C-x k / C-x ← →                other window, close tab, tabs
//   C-x m, or the ◀ / ▶ button             closes or opens the menu window

#ifndef MAESTRO_SHELL_H
#define MAESTRO_SHELL_H

#include <PCH.h>

#include "attributes.h"
#include "frameclock.h"
#include "listpage.h"
#include "maestrobase.h"
#include "menu_model.h"
#include "modal.h"
#include "page.h"
#include "screenlayout.h"

namespace maestro {

/** Esc: back one step (a modal closes, a submenu goes, the keys to the menu).
 */
struct GoBack {};
/** Ctrl+C: Exit's modal. */
struct AskExit {};
/** C-x o: the keys to the other window. */
struct OtherWindow {};
/** C-x k: the active tab closes. */
struct CloseTab {};
/** C-x →: the next tab. */
struct NextTab {};
/** C-x ←: the previous tab. */
struct PreviousTab {};
/** C-x m, or the ◀ / ▶ button: the menu window closes, or opens. */
struct ToggleMenu {};
/** ← (or a) at a tab's edge: the keys to the menu window (opened). */
struct FocusMenu {};
/** → (or d) at the menu's edge: the keys to the tabs' window. */
struct FocusTabs {};

/** What a key does to the windows (Shell::apply()), for people and agents. */
using ShellCommand =
    std::variant<GoBack, AskExit, OtherWindow, CloseTab, NextTab, PreviousTab,
                 ToggleMenu, FocusMenu, FocusTabs>;

/** Which window has the keys, when no modal does. */
enum class Window { kMenu, kTabs };

/**
 * What the Shell asks of the world, so agents and the tests give their own:
 * the terminal's size (the layout follows it), the clock (Exit's cooldown)
 * and whether a build runs.
 */
struct ShellHooks {
  std::function<ftxui::Dimensions()> size;
  std::function<std::chrono::steady_clock::time_point()> now;
  std::function<bool()> build_running;
  /**
   * Whether another run's worker goes: one left in the background, or
   * another maestro's (Runs::running()). None: never.
   */
  std::function<bool()> other_run;
  /**
   * What the menu's Background does: the build's window leaves its worker
   * building and gives the terminal back. None: Shell::quit(), nothing runs
   * that a leaving maestro would end.
   */
  std::function<void()> background = nullptr;

  /** A terminal's: its size, the steady clock, no build running yet. */
  static ShellHooks terminal();
};

/**
 * The windows, the tabs and the modals, and the keys among them. The pages
 * it holds live on the UI thread (the loop's: run()); another thread reaches
 * them through post() only. A closed page is destroyed at the next event,
 * not at once: the button that closed it is still running.
 */
class Shell : public MaestroBase {
 public:
  explicit Shell(ShellHooks hooks);
  ~Shell();
  Shell(const Shell&) = delete;
  Shell& operator=(const Shell&) = delete;

  // The pages.

  /** The main menu, at the bottom of the menu window: once, first. */
  void set_menu(std::unique_ptr<ListPage> menu);
  /** A submenu over the menu (Esc takes it away). */
  void push_menu(std::unique_ptr<ListPage> submenu);
  /** A tab, and the keys to it; one with the same id is shown instead. */
  void open(std::unique_ptr<Page> tab);
  /** The open tab with this id shown, with the keys; false for none. */
  bool focus_tab(std::string_view id);
  /** A modal over everything, with the keys until it closes. */
  void show(std::unique_ptr<Modal> modal);
  /** The top modal goes. */
  void close_modal();
  /** The active tab goes, if it may (Page::closable()). */
  void close_tab();
  /** Tab index goes, if it may: its ❌ on the tab bar. */
  void close_tab(std::size_t index);

  /** What closes a tab, after its title (the user, 2026-12-10). */
  static constexpr std::string_view kCloseMark = "❌";

  // What people and agents do.

  /** A command, as its key would. */
  void apply(const ShellCommand& command);
  /** Ends the loop with this action (the build, tail...). */
  void finish(MenuAction action) MAESTRO_EXCLUDES(app_mutex_);
  /** Ends the loop as Exit's OK does. */
  void quit() MAESTRO_EXCLUDES(app_mutex_);
  /**
   * The terminal back to the user, whatever builds going on (the menu's
   * Background: ShellHooks::background).
   */
  void background();
  /** Destroys the pages closed so far (none of their code is running). */
  void settle();

  // What they see.

  [[nodiscard]] ftxui::Dimensions size() const { return hooks_.size(); }
  [[nodiscard]] std::chrono::steady_clock::time_point now() const {
    return hooks_.now();
  }
  [[nodiscard]] bool build_running() const { return hooks_.build_running(); }
  /** Whether another run's worker goes (ShellHooks::other_run). */
  [[nodiscard]] bool other_run() const {
    return hooks_.other_run != nullptr && hooks_.other_run();
  }
  /**
   * Whether finish(action) would wait, with a message, for a build that
   * runs: Custom Build sets its options only when it won't.
   */
  [[nodiscard]] bool refuses(MenuAction action) const;
  /** The layout for the size now. */
  [[nodiscard]] const ScreenLayout& layout() const;
  /**
   * The keys' line on the last row, the longest that fits in width columns
   * (the short one when none does).
   */
  [[nodiscard]] static std::string_view keys_hint(int width);
  /** Which window has the keys (a modal over it aside). */
  [[nodiscard]] Window focus() const;
  /** Whether the menu window is shown (ToggleMenu closes and opens it). */
  [[nodiscard]] bool menu_open() const { return menu_open_; }
  /** The menu window's width at now, in columns, as it slides. */
  [[nodiscard]] int menu_width(std::chrono::steady_clock::time_point now) const;
  /** The interface's 60 frames a second (frameclock.h). */
  [[nodiscard]] const FrameClock& clock() const { return clock_; }

  /** How long the menu window takes to slide open or shut. */
  static constexpr std::chrono::milliseconds kMenuSlide{180};
  /** The page with the keys: the top modal, the active tab or the menu. */
  Page* focused_page();
  /** The menu window's page: the top submenu, else the main menu. */
  ListPage& menu();
  /** How many menus are stacked (1: the main menu alone). */
  [[nodiscard]] std::size_t menu_depth() const { return menus_.size(); }
  /** The top modal; nullptr for none. */
  Modal* modal();
  /** The tab shown in the tabs' window; nullptr for none. */
  Page* active_tab();
  /** The open tabs, in the bar's order. */
  std::vector<Page*> tabs();
  /** Whether C-x was pressed and waits for its second key. */
  [[nodiscard]] bool chord_pending() const { return chord_; }
  /** Whether the loop ended (finish(), quit()), and with what. */
  [[nodiscard]] bool done() const { return done_; }
  [[nodiscard]] std::optional<MenuAction> outcome() const { return outcome_; }

  // The loop.

  /** The component the loop runs: every page's component under it. */
  ftxui::Component root();
  /**
   * The loop, until finish() or quit(): the action chosen; nullopt when the
   * app ends without one (TerminalUi ending maestro).
   */
  std::optional<MenuAction> run(ftxui::App& app) MAESTRO_EXCLUDES(app_mutex_);
  /**
   * task on the UI thread: through the loop while it runs, at once when it
   * doesn't (the tests, an agent's view of a shell not shown).
   */
  void post(std::function<void()> task) MAESTRO_EXCLUDES(app_mutex_);
  /**
   * From another thread: task on the UI thread, then a frame drawn, while
   * the loop runs; false, task dropped, when it doesn't (before run(), or
   * after it). Unlike post(), never runs task on the caller's thread: what
   * task would take stays with the caller (BuildWindow's inbox) for the
   * next one, or for the UI thread once the loop has ended.
   */
  bool wake(std::function<void()> task) MAESTRO_EXCLUDES(app_mutex_);

 private:
  class View;

  // The View's: the frame, an event, the focus taken by a click.
  ftxui::Element render();
  bool on_event(ftxui::Event event);
  bool on_mouse(ftxui::Event event);
  void focus_child(const ftxui::ComponentBase* child);

  void back();
  // The kRefusals line that keeps action from running now, if any.
  [[nodiscard]] std::optional<std::size_t> refusal(MenuAction action) const;
  void ask_exit();
  void pop_menu();
  void step_tab(std::ptrdiff_t by);
  void bury(ftxui::Component component, std::unique_ptr<Page> page);
  [[nodiscard]] bool menu_focused() const;
  void open_menu();
  void set_menu_open(bool open);
  bool animate(std::chrono::steady_clock::time_point now);
  ftxui::Element tab_bar();
  ftxui::Element menu_toggle();
  ftxui::Element status_line() const;

  ShellHooks hooks_;
  std::shared_ptr<View> view_;
  std::vector<std::unique_ptr<ListPage>> menus_;
  std::vector<std::unique_ptr<Page>> tabs_;
  std::vector<std::unique_ptr<Modal>> modals_;
  // Closed, destroyed at the next event (settle()).
  std::vector<std::unique_ptr<Page>> graveyard_;
  std::size_t active_tab_ = 0;
  Window focus_ = Window::kMenu;
  bool menu_open_ = true;
  // The menu window's share of its width: 1 open, 0 shut, between them as
  // it slides.
  Tween menu_slide_{1.0};
  bool chord_ = false;
  bool done_ = false;
  std::optional<MenuAction> outcome_;
  // The tab bar's titles in the last frame, where a touch lands.
  std::vector<ftxui::Box> title_boxes_;
  // Each tab's ❌ in the last frame (an empty box for one that can't close).
  std::vector<ftxui::Box> close_boxes_;
  // The ◀ / ▶ in the last frame.
  ftxui::Box toggle_box_;
  Mutex app_mutex_;
  ftxui::App* app_ MAESTRO_GUARDED_BY(app_mutex_) = nullptr;
  // Last: its thread stops before what its tick uses goes.
  FrameClock clock_;
};

}  // namespace maestro

#endif  // MAESTRO_SHELL_H
