// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_BUILDVIEW_H
#define MAESTRO_BUILDVIEW_H

#include <PCH.h>

#include "linecolor.h"
#include "maestrobase.h"

namespace maestro {

/**
 * The terminal's view of a run, line by line (the user, 2026-12-05: "coloque
 * um cronômetro e corte a linha [...] e diga o que está sendo feito [...]
 * 5: cmake:..; 45: vcpkg:..; 88: qt-moc:..; 103: qml ... C++-pch ... C++
 * unity ... Linker...; e um resumo em uma linha no chão").
 *
 * Each stamped line of the run log shows as `<seconds>: <phase>: <text>`,
 * the seconds since the run began and what the build is doing (phase()),
 * cut to the terminal's width so it never wraps. Under the lines, one line
 * stays on the floor of the terminal: the phase, ninja's progress, the
 * warnings and errors so far and the stopwatch, the run's time, as the last
 * thing on it. When the run ends that line gives way to the summary: how
 * long each phase took. The log file keeps its stamps as they are; only the
 * screen changes.
 */
class BuildView : public MaestroBase {
 public:
  /** The terminal's width in columns, asked each time (it can change). */
  using Width = std::function<std::size_t()>;

  /** colored: termcolor's colors on the lines and the floor. */
  explicit BuildView(Width width = terminal_width, bool colored = true);

  /** stdout's columns (TIOCGWINSZ), else $COLUMNS, else 80. */
  static std::size_t terminal_width();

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

  /** The floor drawn again, the stopwatch at elapsed seconds. */
  void tick(std::ostream& out, std::int64_t elapsed);

  /** The floor taken away, as before a line that isn't the view's. */
  void clear(std::ostream& out);

  /** The run ended after total seconds: the floor becomes the summary. */
  void finish(std::ostream& out, std::int64_t total);

  /** The floor's text at elapsed seconds, width wide at most. */
  [[nodiscard]] std::string floor(std::int64_t elapsed) const;

  /** The summary at total seconds: each phase's time, in their order. */
  [[nodiscard]] std::string summary(std::int64_t total) const;

 private:
  // The time since the last stamped line goes to the phase that line was in.
  void account(std::int64_t at);

  Width width_;
  bool colored_;
  std::string phase_ = "maestro";
  std::int64_t last_at_ = 0;
  std::int64_t elapsed_ = 0;
  std::vector<std::pair<std::string, std::int64_t>> spent_;
  std::optional<std::pair<int, int>> progress_;
  int warnings_ = 0;
  int errors_ = 0;
  bool floor_shown_ = false;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDVIEW_H
