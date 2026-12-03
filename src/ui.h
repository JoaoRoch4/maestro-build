// SPDX-License-Identifier: BSD-3-Clause

// How maestro talks to the user while it works (the user, 2026-12-01): the
// questions on a thread of their own, the animation on another, so waiting
// for an answer never freezes the work: a question returns a future at once,
// and the work goes on with what doesn't need the answer.

#ifndef MAESTRO_UI_H
#define MAESTRO_UI_H

#include <PCH.h>

#include "maestrobase.h"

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
  /** Whether ask() reaches someone. */
  virtual bool interactive() const = 0;
  /**
   * A program takes the terminal (maestro/py's steps): nothing is drawn, and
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
 * keys and Enter, or a touch) on one std::jthread, the spinner on another,
 * every write under one mutex. Without a terminal on stdout, lines only (a
 * status becomes a line: the logs through `native` and buildmcp stay
 * clean); without one on stdin too, no questions.
 */
class TerminalUi : public Ui {
 public:
  TerminalUi();
  ~TerminalUi() override;

  void say(const std::string& line) override;
  void status(const std::string& text) override;
  std::future<std::optional<std::size_t>> ask(
      const std::string& title,
      const std::vector<std::string>& options) override;
  bool interactive() const override { return interactive_; }
  void hand_over() override;
  void take_back() override;

 private:
  struct Question {
    std::string title;
    std::vector<std::string> options;
    std::promise<std::optional<std::size_t>> answer;
  };

  void animate(const std::stop_token& stop);
  void answer_questions(const std::stop_token& stop);
  // The menu, on the asker's thread, without the mutex held.
  std::optional<std::size_t> run_question(const Question& question);
  // Under mutex_: whether the spinner may draw; the line cleared, drawn
  // again, or the lines said while the terminal was taken.
  bool drawing() const;
  void clear_line();
  void draw_line();
  void flush_pending();

  bool interactive_;
  bool animated_;
  std::mutex mutex_;
  std::condition_variable_any wake_;
  std::string status_;
  std::chrono::steady_clock::time_point since_;
  std::size_t frame_ = 0;
  bool drawn_ = false;
  bool asking_ = false;        // A menu is on the screen.
  bool handed_over_ = false;   // A program owns the terminal.
  ftxui::App* app_ = nullptr;  // The menu's, while it runs.
  std::vector<std::string> pending_;
  std::deque<std::unique_ptr<Question>> questions_;
  // Last: they stop (and join) before the state above goes.
  std::jthread animator_;
  std::jthread asker_;
};

/** For the tests: answers as answer() says, keeps what it was told. */
class ScriptedUi : public Ui {
 public:
  explicit ScriptedUi(
      std::function<std::optional<std::size_t>(const std::string&)> answer =
          nullptr)
      : answer_(std::move(answer)) {}

  void say(const std::string& line) override;
  void status(const std::string& text) override;
  std::future<std::optional<std::size_t>> ask(
      const std::string& title,
      const std::vector<std::string>& options) override;
  bool interactive() const override { return answer_ != nullptr; }
  void hand_over() override {}
  void take_back() override {}

  std::vector<std::string> lines() const;
  std::vector<std::string> questions() const;

 private:
  std::function<std::optional<std::size_t>(const std::string&)> answer_;
  mutable std::mutex mutex_;
  std::vector<std::string> lines_;
  std::vector<std::string> questions_;
};

}  // namespace maestro

#endif  // MAESTRO_UI_H
