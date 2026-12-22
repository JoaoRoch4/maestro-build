// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_LINECOLOR_H
#define MAESTRO_LINECOLOR_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * The screen's colors for a run log's lines; the log file stays plain.
 *
 * Each stamped line (`HH:MM:SS  <run's time>  <text>`, as the steps write them)
 * gets how long it took since the line before it, and every column a color of
 * its own (the user, 2026-11-20: "separa por cada coluna uma cor diferente",
 * "cor e duração de cada linha"): the hour blue, the run's time magenta, the
 * time since the line before by how long (under a second dark, up to ten
 * yellow, more red), and the text by its kind (kind()). The time comes from
 * the stamps, not from when the line arrives: tail -F reads once a second.
 * py/'s steps/linecolor.py, in C++.
 *
 * The colors are termcolor's (the user, 2026-12-01: "usa o termcolor para o
 * script ser compatível com o Windows"): ANSI escapes on a POSIX terminal,
 * the console's own attributes on Windows. So it paints into a stream, never
 * into a string: Windows' colors exist only on the console's std::cout.
 */
class LineColor : public MaestroBase {
 public:
  /** What a line's text is, which picks its color. */
  enum class Kind {
    kPlain,   /**< No color. */
    kStep,    /**< `==> `: bold cyan. */
    kDone,    /**< `Done in `: green. */
    kError,   /**< The word error or failed, or a `maestro: ` line: bold red. */
    kWarning, /**< The word warning, or Kotlin's `w: `: yellow. */
  };

  /** A day of the calendar, as a stamp writes it: `DD/MM/YYYY`. */
  struct Date {
    std::int64_t day = 0;   /**< From 1. */
    std::int64_t month = 0; /**< From 1. */
    std::int64_t year = 0;  /**< As written: 2026. */
    bool operator==(const Date&) const = default;
  };

  /**
   * A stamped line's parts: `DD/MM/YYYY HH:MM:SS <run's time>  <text>`
   * (the date since 2026-12-09), or `HH:MM:SS <run's time>  <text>`.
   */
  struct Stamp {
    std::optional<Date> date; /**< The day; older logs have none. */
    std::int64_t hours = 0;   /**< The hour of the day. */
    std::int64_t minutes = 0; /**< Its minute. */
    std::int64_t seconds = 0; /**< Its second. */
    std::string_view run;     /**< The run's time so far, m:ss or h:mm:ss. */
    std::string_view text;    /**< The rest, without the newline. */
  };

  /** A line without its newline split into its stamp; nullopt unstamped. */
  static std::optional<Stamp> split(std::string_view body);

  /**
   * Whether stdout gets colors: a terminal, and no NO_COLOR. Without them
   * `maestro tail` leaves tail's lines as they are.
   */
  static bool wanted();

  /**
   * The kind of a line's text: the words in any case and whole (as `\b` in
   * the Python's regular expressions: -Werror and "0 errors" are no error),
   * and `buildApk: ` lines too, which older logs have. A CMake probe's
   * answer (`-- Performing Test X - Failed`) is plain.
   */
  static Kind kind(std::string_view text);

  /**
   * Whether an error's block begins at a line's text: ninja's `FAILED: `
   * (the file and its command, before what the compiler said), a compiler's
   * or a linker's `error: `, CMake's, Gradle's and Kotlin's own. Narrower
   * than kind(), which colors every line that talks of an error.
   */
  static bool starts_error(std::string_view text);

  /** A duration as m:ss, or h:mm:ss from an hour on. */
  static std::string length(std::int64_t seconds);

  /** A date as the stamps write it, DD/MM/YYYY (the user's d/m/a). */
  static std::string day(const Date& date);

  /** +Ns, or +m:ss from a minute on, six wide, colored by how long. */
  static void took(std::ostream& out, std::int64_t seconds);

  /** line (with its newline, if it has one) to out, as the screen shows it. */
  void paint(std::ostream& out, std::string_view line);

 private:
  std::optional<std::int64_t> last_; /**< The line before's hour, in s. */
};

}  // namespace maestro

#endif  // MAESTRO_LINECOLOR_H
