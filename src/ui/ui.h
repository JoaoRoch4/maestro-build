// SPDX-License-Identifier: BSD-3-Clause

// How maestro talks to the user while it works (the user, 2026-12-01): the
// questions and the menu on a thread of their own, the animation on another,
// so waiting for an answer never freezes the work: a question or the menu
// returns a future at once, and the work goes on with what doesn't need the
// answer.

#ifndef MAESTRO_UI_H
#define MAESTRO_UI_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"
#include "menu_model.h"

namespace ftxui {
class App;
}  // namespace ftxui

namespace maestro {

/** What the work tells the user and asks; every call is thread-safe. */
class Ui : public MaestroBase {
 public:
  Ui() = default;
  Ui(const Ui&) = delete;
  Ui& operator=(const Ui&) = delete;
  virtual ~Ui() = default;

  /** A line, above the animation. */
  virtual void say(const std::string& line) = 0;
  /** What is going on now, beside the spinner; empty stops it. */
  virtual void status(const std::string& text) = 0;
  /**
   * One of options, chosen in a menu on the input thread: its index, or
   * nullopt for Ctrl+C or Esc. Ready at once with nullopt when nobody can
   * answer (no terminal: through `native` or buildmcp), so a run without a
   * terminal never waits.
   */
  virtual std::future<std::optional<std::size_t>> ask(
      const std::string& title, const std::vector<std::string>& options) = 0;
  /**
   * The build's menu (menu.h), full screen, on the input thread: the
   * action chosen, or nullopt for Ctrl+C. Ready at once with nullopt when
   * nobody can answer, as ask(). model is the menu's until the future is
   * ready: the caller reads it only then.
   */
  virtual std::future<std::optional<MenuAction>> menu(MenuModel& model) = 0;
  /** Whether ask() and menu() reach someone. */
  virtual bool interactive() const = 0;
  /**
   * A program takes the terminal (a run followed, tail): nothing is drawn, and
   * no question asked, until take_back(); the lines said meanwhile come out
   * then. A question on the screen keeps the terminal: hand_over() waits for
   * its answer (the program and the menu would both read the keys).
   */
  virtual void hand_over() = 0;
  /** The terminal is maestro's again. */
  virtual void take_back() = 0;
};

/**
 * The terminal's: the questions (an FTXUI menu below the output: the arrow
 * keys and Enter, or a touch) and the build's menu on one std::jthread, one
 * at a time, the spinner on another, every write under one mutex; the
 * thread that asked only waits if it reads the future. Without a terminal on
 * stdout, lines only (a status becomes a line: the logs through `native` and
 * buildmcp stay clean); without one on stdin too, no questions.
 */
class TerminalUi : public Ui {
 public:
  TerminalUi();
  ~TerminalUi() override;

  void say(const std::string& line) override MAESTRO_EXCLUDES(mutex_);
  void status(const std::string& text) override MAESTRO_EXCLUDES(mutex_);
  std::future<std::optional<std::size_t>> ask(
      const std::string& title,
      const std::vector<std::string>& options) override
      MAESTRO_EXCLUDES(mutex_);
  std::future<std::optional<MenuAction>> menu(MenuModel& model) override
      MAESTRO_EXCLUDES(mutex_);
  bool interactive() const override { return interactive_; }
  void hand_over() override MAESTRO_EXCLUDES(mutex_);
  void take_back() override MAESTRO_EXCLUDES(mutex_);

 private:
  // What the input thread shows: a question or the menu. run() shows it
  // and keeps the answer; drop() answers nothing (maestro ends first).
  struct Screen {
    std::function<void()> run;
    std::function<void()> drop;
  };

  void animate(const std::stop_token& stop) MAESTRO_EXCLUDES(mutex_);
  void answer_questions(const std::stop_token& stop) MAESTRO_EXCLUDES(mutex_);
  // A question's menu, on the input thread, without the mutex held.
  std::optional<std::size_t> run_question(
      const std::string& title, const std::vector<std::string>& options)
      MAESTRO_EXCLUDES(mutex_);
  // Takes mutex_: the FTXUI app on the screen, which the destructor ends as
  // Esc would; nullptr when it's gone.
  void attach(ftxui::App* app) MAESTRO_EXCLUDES(mutex_);
  // Under mutex_: whether the spinner may draw; the line cleared, drawn
  // again, or the lines said while the terminal was taken.
  bool drawing() const MAESTRO_REQUIRES(mutex_);
  void clear_line() MAESTRO_REQUIRES(mutex_);
  void draw_line() MAESTRO_REQUIRES(mutex_);
  void flush_pending() MAESTRO_REQUIRES(mutex_);

  // Set once, before the threads start.
  bool interactive_;
  bool animated_;
  Mutex mutex_;
  std::condition_variable_any wake_;
  std::string status_ MAESTRO_GUARDED_BY(mutex_);
  std::chrono::steady_clock::time_point since_ MAESTRO_GUARDED_BY(mutex_);
  std::size_t frame_ MAESTRO_GUARDED_BY(mutex_) = 0;
  bool drawn_ MAESTRO_GUARDED_BY(mutex_) = false;
  // A question or the menu is on the screen.
  bool asking_ MAESTRO_GUARDED_BY(mutex_) = false;
  // A program owns the terminal.
  bool handed_over_ MAESTRO_GUARDED_BY(mutex_) = false;
  // The menu's, while it runs.
  ftxui::App* app_ MAESTRO_GUARDED_BY(mutex_) = nullptr;
  std::vector<std::string> pending_ MAESTRO_GUARDED_BY(mutex_);
  std::deque<Screen> screens_ MAESTRO_GUARDED_BY(mutex_);
  // Last: they stop (and join) before the state above goes.
  std::jthread animator_;
  std::jthread asker_;
};

/**
 * For the tests: answers as answer() says and the menu as menu_answer()
 * does (on the caller's thread, the future ready at once), keeps what it
 * was told.
 */
class ScriptedUi : public Ui {
 public:
  using MenuAnswer = std::function<std::optional<MenuAction>(MenuModel&)>;

  explicit ScriptedUi(
      std::function<std::optional<std::size_t>(const std::string&)> answer =
          nullptr,
      MenuAnswer menu_answer = nullptr)
      : answer_(std::move(answer)), menu_answer_(std::move(menu_answer)) {}

  void say(const std::string& line) override MAESTRO_EXCLUDES(mutex_);
  void status(const std::string& text) override MAESTRO_EXCLUDES(mutex_);
  std::future<std::optional<std::size_t>> ask(
      const std::string& title,
      const std::vector<std::string>& options) override
      MAESTRO_EXCLUDES(mutex_);
  std::future<std::optional<MenuAction>> menu(MenuModel& model) override
      MAESTRO_EXCLUDES(mutex_);
  bool interactive() const override {
    return answer_ != nullptr || menu_answer_ != nullptr;
  }
  void hand_over() override MAESTRO_EXCLUDES(mutex_);
  void take_back() override MAESTRO_EXCLUDES(mutex_);

  [[nodiscard]] std::vector<std::string> lines() const MAESTRO_EXCLUDES(mutex_);
  [[nodiscard]] std::vector<std::string> questions() const
      MAESTRO_EXCLUDES(mutex_);
  /** How many times the terminal went to a program and came back. */
  [[nodiscard]] int handed_over() const MAESTRO_EXCLUDES(mutex_);

 private:
  std::function<std::optional<std::size_t>(const std::string&)> answer_;
  MenuAnswer menu_answer_;
  mutable Mutex mutex_;
  std::vector<std::string> lines_ MAESTRO_GUARDED_BY(mutex_);
  std::vector<std::string> questions_ MAESTRO_GUARDED_BY(mutex_);
  int handed_over_ MAESTRO_GUARDED_BY(mutex_) = 0;
  bool taken_ MAESTRO_GUARDED_BY(mutex_) = false;
};

}  // namespace maestro

#endif  // MAESTRO_UI_H
