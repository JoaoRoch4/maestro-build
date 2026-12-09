// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SCROLLPAGE_H
#define MAESTRO_SCROLLPAGE_H

#include <PCH.h>

#include "maestrobase.h"
#include "page.h"

namespace maestro {

/** Moves by this many lines (up when negative). */
struct ScrollLines {
  std::ptrdiff_t lines;
};
/** Moves by this many views (PageUp, PageDown). */
struct ScrollPages {
  std::ptrdiff_t pages;
};
/** To the first line. */
struct ScrollHome {};
/** To the end, followed. */
struct ScrollEnd {};

/** What a key or the wheel does to a view of lines. */
using ScrollCommand =
    std::variant<ScrollLines, ScrollPages, ScrollHome, ScrollEnd>;

/**
 * Where a view of lines stands: the first line shown, or the end, followed.
 * The rule the build's tab needs (the user, 2026-12-06: "não roube o scroll
 * como acontece agora"): new lines move the view only when it was at the
 * end; scrolled up, it stays where the user left it until they come back
 * to the end.
 */
class Scroller : public MaestroBase {
 public:
  /** follow: start at the end (a log), else at the top (a text). */
  explicit Scroller(bool follow) : following_(follow) {}

  /** The first line shown of count lines, height of them at a time. */
  [[nodiscard]] std::size_t top(std::size_t count, std::size_t height) const;
  /** Whether the view keeps to the end as lines come. */
  [[nodiscard]] bool following() const { return following_; }

  /**
   * Moves by lines (up when negative), within the lines; reaching the end
   * follows it again.
   */
  void by(std::ptrdiff_t lines, std::size_t count, std::size_t height);
  /** The first line, not following. */
  void home();
  /** The end, followed. */
  void end();
  /** command on count lines, height at a time. */
  void apply(const ScrollCommand& command, std::size_t count,
             std::size_t height);

 private:
  std::size_t top_ = 0;
  bool following_;
};

/**
 * Lines that scroll: the arrows, PageUp and PageDown, Home and End, the
 * mouse wheel (a finger's swipe on Termux). A subclass gives the lines;
 * footer() may add buttons under them.
 */
class ScrollPage : public Page {
 public:
  ScrollPage(std::string id, std::string title, bool follow);

  /** The scroll's state, for agents and the tests. */
  [[nodiscard]] const Scroller& scroller() const MAESTRO_LIFETIMEBOUND {
    return scroller_;
  }

  /**
   * The command a key or the wheel is: the arrows up and down, PageUp,
   * PageDown, Home, End, the wheel; nullopt for any other event.
   */
  static std::optional<ScrollCommand> command_for(ftxui::Event event);

  /** The view moved by command; height is the view's, in lines. */
  void scroll(const ScrollCommand& command, std::size_t height);

 protected:
  /** The lines, asked at every frame. */
  virtual std::vector<std::string> lines() const = 0;
  /** One line as the screen shows it: text() cuts, paragraph() wraps. */
  virtual ftxui::Element line(const std::string& text) const;
  /** Buttons under the lines; nullptr for none. */
  virtual ftxui::Component footer() { return nullptr; }

  ftxui::Component make() override;

 private:
  // The view's height in the last frame (the keys move by it).
  std::size_t height() const;

  Scroller scroller_;
  ftxui::Box box_;
};

/**
 * Text that doesn't change, from the top: About, Help's pages, and every
 * tab still to come (AutorTodo.md's "depois") as a page saying what it will
 * be.
 */
class TextPage : public ScrollPage {
 public:
  TextPage(std::string id, std::string title, std::vector<std::string> text);

 protected:
  std::vector<std::string> lines() const override { return text_; }
  ftxui::Element line(const std::string& text) const override;

 private:
  std::vector<std::string> text_;
};

/** What a LogPage's buttons do; a null one leaves its button out. */
struct LogActions {
  std::function<void()> cancel;
  std::function<void()> redo;
  /** Whether redo shows: the files changed since the run began. */
  std::function<bool()> files_changed;
};

/**
 * A log that grows (the build's tab, to come): lines added at the end,
 * the view following them only from the end (Scroller), and at its foot
 * Cancel and, when the files changed, Redo (the user: "não roda a pé da
 * página de Build um botão para cancelar ou refazer caso os arquivos tenham
 * atualizado"). Lines come on the UI thread (Shell::post()).
 */
class LogPage : public ScrollPage {
 public:
  LogPage(std::string id, std::string title, LogActions actions);

  void append(std::string line);
  std::vector<Control> controls() override;

 protected:
  std::vector<std::string> lines() const override { return lines_; }
  ftxui::Component footer() override;

 private:
  LogActions actions_;
  std::vector<std::string> lines_;
};

}  // namespace maestro

#endif  // MAESTRO_SCROLLPAGE_H
