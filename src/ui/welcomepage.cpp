// SPDX-License-Identifier: BSD-3-Clause

#include "welcomepage.h"

#include <PCH.h>

#include "screenlook.h"

namespace maestro {

WelcomePage::WelcomePage(std::string project)
    : Page("welcome", "maestro"), project_(std::move(project)) {}

bool WelcomePage::animate(FrameTime::time_point now) {
  // The first frame starts the notes; they come in along the curve.
  if (!notes_) {
    notes_.emplace(0.0, ease_linear);
    notes_->start(static_cast<double>(kNotes.size()), kNotesIn, now);
  }
  notes_shown_ = static_cast<std::size_t>(notes_->value(now));
  return notes_->running(now);
}

ftxui::Component WelcomePage::make() {
  return ftxui::Renderer([this] {
    ftxui::Elements notes;
    for (std::size_t i = 0; i < kNotes.size(); ++i) {
      // A note not in yet keeps its place, so none moves as they come.
      const std::string glyph =
          i < notes_shown_ ? std::string(kNotes.at(i)) : std::string(" ");
      notes.push_back(ftxui::text(glyph + " ") |
                      ftxui::color(ftxui::Color::Cyan));
    }
    ftxui::Element card =
        ftxui::vbox({
            ftxui::text("m a e s t r o") | ftxui::bold | ftxui::hcenter,
            ftxui::text(project_ + "'s build") |
                ftxui::color(ScreenLook::color(ScreenLook::ui().menu_text)) |
                ftxui::hcenter,
        }) |
        ftxui::borderRounded;
    return ftxui::vbox({
               ftxui::filler(),
               ftxui::hbox(std::move(notes)) | ftxui::hcenter,
               card | ftxui::hcenter,
               ftxui::text("╲") | ftxui::hcenter,
               ftxui::text(""),
               ftxui::paragraphAlignCenter(
                   "Build is in the menu on the left; Build Config sets "
                   "the options."),
               ftxui::text(""),
               ftxui::paragraphAlignCenter(
                   "◀ closes the menu, ▶ opens it again (C-x m)."),
               ftxui::paragraphAlignCenter("Exit or Ctrl+C leaves."),
               ftxui::filler(),
           }) |
           ftxui::flex;
  });
}

}  // namespace maestro
