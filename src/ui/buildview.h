// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_BUILDVIEW_H
#define MAESTRO_BUILDVIEW_H

#include <PCH.h>

#include "linecolor.h"
#include "maestrobase.h"
#include "messageline.h"

namespace maestro {

/**
 * The terminal's view of a run, message by message.
 *
 * Each stamped line of the run log is a message, shown as (the user,
 * 2026-12-09: "Mensagem numero [...] Contexto: mesagem. hora de inicio
 * (animação similar a do npm. até terminar. Não quebre a linha ainda!
 * Depois: ) hora do termino. Duração da linha. Duração atual de build.
 * Ponto e vigula. Quebra a linha."):
 *
 *     #12 vcpkg: -- Building arm64-android36-dbg 15:05:07 ⠋ +2:13
 *
 * its number (messages, not the screen's rows: a long one goes on in rows of
 * its own, behind LineLayout::kIndent, the user's choice), what the build is
 * doing (phase()), the text and the hour it began, then npm's spinner while it
 * is the last one and its own stopwatch. When the next message comes, the line
 * is done:
 *
 *     #12 vcpkg: -- Building arm64-android36-dbg 15:05:07 15:19:22 +14:15
 * 31:12;
 *
 * the hour it ended, how long it took, the run's time then and a semicolon.
 * From a minute on, the whole line's background says how long it took
 * (TermLook::heat()): a soft green, amber, dark wine at five minutes, red 255
 * from fifteen on ("De cor de fundo verde ameralo de até vinho escuro +5m
 * dependo do tempo +15m vermelho 255"; "o fundo verde é quando passa de 1m"),
 * the text black or white, whichever reads on it. Under a minute, the
 * terminal's background and the colors of the line's kind. The date shows
 * once, on the first message and when the day changes; the log's stamps
 * have it on every line.
 *
 * Under the last message one line stays on the floor of the terminal (the
 * user, 2026-12-05: "um resumo em uma linha no chão"): the phase, ninja's
 * progress, the warnings and errors so far and the stopwatch, the run's
 * time, as the last thing on it. When the run ends that line gives way to
 * the summary: how long each phase took.
 *
 * When the terminal changes width (a pinch in Termux, Ctrl and the mouse's
 * wheel in a PC's terminal: the user, 2026-12-09, "recalcular o tamanho com
 * a pinça no terminal quando afastar ele refaz as linhas"), the screen is
 * drawn again at the new width from the messages the view keeps. The log
 * file keeps its stamps as they are; only the screen changes.
 */
class BuildView : public MaestroBase {
 public:
  /** The terminal's columns or rows, asked each time (they can change). */
  using Size = std::function<std::size_t()>;

  /** colored: termcolor's colors on the lines and the floor. */
  explicit BuildView(Size width = terminal_width, bool colored = true,
                     Size height = terminal_height);

  /** stdout's columns (TIOCGWINSZ), else $COLUMNS, else 80. */
  static std::size_t terminal_width();

  /** stdout's rows (TIOCGWINSZ), else $LINES, else 24. */
  static std::size_t terminal_height();

  /**
   * What a line says the build is doing, or current when it says nothing
   * new: a step's header names it (`==> configure` is cmake), and ninja's
   * `[n/m]` lines their kind (qt-moc, qml, qt-rcc, C++ pch, C++ unity, C++,
   * linker); vcpkg's and Gradle's lines theirs.
   */
  static std::string phase(std::string_view text, std::string_view current);

  /**
   * text in at most columns columns (a UTF-8 character is one), its
   * terminal escapes and carriage returns dropped and tabs made spaces; `…`
   * as the last column when it was cut.
   */
  static std::string cut(std::string_view text, std::size_t columns);

  /** m:ss or h:mm:ss as seconds; nullopt if it isn't one. */
  static std::optional<std::int64_t> seconds_of(std::string_view run);

  /** A line of the log (its newline, if any, included) out to the screen. */
  void line(std::ostream& out, std::string_view raw);

  /**
   * The last message and the floor drawn again, the spinner a step on and
   * the stopwatch at elapsed seconds.
   */
  void tick(std::ostream& out, std::int64_t elapsed);

  /**
   * The last message and the floor taken away, as before a line that isn't
   * the view's; the next tick or line draws them again, under it.
   */
  void clear(std::ostream& out);

  /**
   * The view stops following: the floor taken away and the last message
   * left as it is, `…` where its spinner was (it hasn't ended).
   */
  void leave(std::ostream& out);

  /**
   * The run ended after total seconds: the last message is done then, and
   * the floor becomes the summary.
   */
  void finish(std::ostream& out, std::int64_t total);

  /**
   * A message as a window draws it (BuildPage): its pieces, its kind, and
   * how long it took or has been running.
   */
  struct Entry {
    LinePieces pieces;                              /**< What it shows. */
    LineColor::Kind kind = LineColor::Kind::kPlain; /**< Its weight. */
    std::int64_t seconds = 0; /**< Its time: the background's. */
  };

  /** A line of the log taken in, nothing drawn: a window draws entries(). */
  void read(std::string_view raw);
  /**
   * The run's time now, nothing drawn: the open message's stopwatch at it,
   * the spinner a step on.
   */
  void advance(std::int64_t elapsed);
  /** The run ended after total seconds, nothing drawn: the last message done.
   */
  void close(std::int64_t total);
  /** The messages kept, oldest first; the open one last, its spinner on. */
  [[nodiscard]] std::vector<Entry> entries() const;
  /** The run's time as the last tick or line said it. */
  [[nodiscard]] std::int64_t elapsed() const { return elapsed_; }

  /** The floor's text at elapsed seconds, width wide at most. */
  [[nodiscard]] std::string floor(std::int64_t elapsed) const;

  /** The summary at total seconds: each phase's time, in their order. */
  [[nodiscard]] std::string summary(std::int64_t total) const;

 private:
  /** A line of the log as a message. */
  struct Message {
    int number = 0;                                 /**< From 1, in order. */
    std::string phase;                              /**< What it was doing. */
    std::string text;                               /**< Without escapes. */
    LineColor::Kind kind = LineColor::Kind::kPlain; /**< Its weight. */
    std::int64_t clock = 0; /**< The hour it began, in seconds of the day. */
    std::int64_t at = 0;    /**< The run's time it began, in seconds. */
    std::optional<LineColor::Date> date; /**< The day; older logs: none. */
    bool dated = false; /**< Its date shown: the first, or a new day. */
  };

  /** A message that ended. */
  struct Done {
    Message message;            /**< What it said. */
    std::int64_t took = 0;      /**< How long it lasted, in seconds. */
    std::int64_t build = 0;     /**< The run's time when it ended. */
    std::int64_t end_clock = 0; /**< The hour it ended, as clock. */
    std::optional<LineColor::Date> end_date; /**< The day it ended. */
  };

  /** An empty line of the log: a step's end. */
  struct Blank {};

  /** What the screen holds above the last message. */
  using Shown = std::variant<Done, Blank>;

  // The time since the last stamped line goes to the phase that line was in.
  void account(std::int64_t at);

  // The line taken as the next message, or a blank: the message before it
  // ends, and what ended goes to shown_. How many entries shown_ got.
  std::size_t take(std::string_view raw);
  // The run ended after total: the open message done; the entries added.
  std::size_t close_run(std::int64_t total);

  // The message before ends at at, clock, date, with the blanks that
  // waited.
  std::size_t end_open(std::int64_t at, std::int64_t clock,
                       std::optional<LineColor::Date> date);

  // An entry for shown_, the oldest dropped past the screen's worth.
  void keep(Shown shown);

  // The width now; if the screen was drawn at another one, drawn again.
  std::size_t refit(std::ostream& out);

  // The whole screen drawn again at width: the last entries that fit, the
  // open message and the floor.
  void repaint(std::ostream& out, std::size_t width);

  // The open message and the floor erased: the cursor at the start of
  // where the open message began.
  void take_live(std::ostream& out);

  // The open message (spinner) and the floor drawn at width.
  void put_live(std::ostream& out, std::size_t width);

  // An entry of shown_ drawn, with its newline (std::visit picks the one).
  void put(std::ostream& out, const Done& done, std::size_t width) const;
  void put(std::ostream& out, const Blank& blank, std::size_t width) const;

  // pieces drawn as a message of kind that lasted seconds, with its
  // newline (MessageLine): its rows on a terminal width wide.
  std::size_t paint(std::ostream& out, LinePieces pieces, LineColor::Kind kind,
                    std::int64_t seconds, std::size_t width) const;

  // A message's pieces up to when it began: number, phase, text, hour.
  static LinePieces head_of(const Message& message);

  // When a message began: its hour, its date before it when it's dated.
  static std::string start_text(const Message& message);

  // The open message's line: mark (a spinner's frame or `…`) after its
  // hour, then how long it has been running, its own stopwatch.
  static LinePieces open_text(const Message& message, std::string_view mark,
                              std::int64_t running);

  // A done message's line, its times after it and the semicolon; a blank's,
  // empty.
  static LinePieces text_of(const Done& done);
  static LinePieces text_of(const Blank& blank);

  Size width_;
  bool colored_;
  Size height_;
  std::string phase_ = "maestro";
  std::int64_t last_at_ = 0;
  std::int64_t elapsed_ = 0;
  std::vector<std::pair<std::string, std::int64_t>> spent_;
  std::optional<std::pair<int, int>> progress_;
  int warnings_ = 0;
  int errors_ = 0;
  int messages_ = 0;
  std::optional<Message> open_;
  // The last message's date: the next shows its own only when it differs.
  std::optional<LineColor::Date> last_date_;
  // Empty lines that came while a message was open: shown after it ends.
  std::size_t blanks_ = 0;
  std::deque<Shown> shown_;
  // The rows the open message takes on the screen; 0 when it isn't drawn.
  std::size_t open_rows_ = 0;
  bool floor_shown_ = false;
  // The width the screen was drawn at; 0 before anything was.
  std::size_t drawn_width_ = 0;
  std::size_t frame_ = 0;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDVIEW_H
