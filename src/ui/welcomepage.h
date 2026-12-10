// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_WELCOMEPAGE_H
#define MAESTRO_WELCOMEPAGE_H

#include <PCH.h>

#include "frameclock.h"
#include "page.h"

namespace maestro {

/**
 * The tab `maestro` opens with, beside the menu (the user, 2026-12-10:
 * "quando você digita maestro no terminal ... faz ele abrir com a janela
 * normal mesmo, com a barra lateral e um terminal vazio ou com alguma coisa
 * escrita mesmo. Pode até ser um desenho"): a drawing, the project, and how
 * the window works. The notes come in one by one on the first frames (the
 * FrameClock), then the clock rests.
 */
class WelcomePage : public Page {
 public:
  explicit WelcomePage(std::string project = "OwlView");

  bool animate(FrameTime::time_point now) override;

  /** The notes over the drawing. */
  static constexpr std::array<std::string_view, 6> kNotes = {"♪", "♫", "♩",
                                                             "♬", "♪", "♫"};
  /** How long the notes take to come in. */
  static constexpr std::chrono::milliseconds kNotesIn{900};

  /** How many notes show now (all, once they came in). */
  [[nodiscard]] std::size_t notes_shown() const { return notes_shown_; }

 protected:
  ftxui::Component make() override;

 private:
  std::string project_;
  std::optional<Tween> notes_;
  std::size_t notes_shown_ = 0;
};

}  // namespace maestro

#endif  // MAESTRO_WELCOMEPAGE_H
