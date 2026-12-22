// SPDX-License-Identifier: BSD-3-Clause

#include "buildpage.h"

#include <PCH.h>

#include "linecolor.h"
#include "overloaded.h"
#include "screenlook.h"
#include "scrollpage.h"

namespace maestro {

namespace {

// Before the first frame, the log's area as a terminal's.
constexpr std::size_t kFirstColumns = 80;
constexpr std::size_t kFirstHeight = 24;

// A box's columns or rows; 0 for one not laid out yet.
std::size_t span_of(int min, int max) {
  return max >= min ? static_cast<std::size_t>(max - min + 1) : 0;
}

}  // namespace

BuildPage::BuildPage(std::string preset, BuildControls& controls)
    : Page(std::string(kId), std::format("Build {}", preset)),
      controls_(controls),
      view_([this] { return columns(); }, /*colored=*/false,
            [this] { return height(); }) {}

std::span<const BuildPage::Button> BuildPage::buttons() {
  static constexpr auto kButtons = std::to_array<Button>({
      {.id = "stop",
       .label = [](const BuildPage&) { return std::string("Stop"); },
       .shown =
           [](const BuildPage& page) {
             return page.state_ == RunState::kRunning;
           },
       .on = [](const BuildPage&) { return false; },
       .press =
           [](BuildPage& page) {
             page.controls_.stop();
             page.state_ = RunState::kEnded;
           }},
      {.id = "pause",
       .label =
           [](const BuildPage& page) {
             return std::string(page.state_ == RunState::kPaused ? "Resume"
                                                                 : "Pause");
           },
       .shown =
           [](const BuildPage& page) {
             return page.state_ != RunState::kEnded;
           },
       .on =
           [](const BuildPage& page) {
             return page.state_ == RunState::kPaused;
           },
       .press =
           [](BuildPage& page) {
             // Pause keeps what was built; Resume builds on from it.
             const bool paused = page.state_ == RunState::kPaused;
             if (paused) {
               page.controls_.resume();
             } else {
               page.controls_.pause();
             }
             page.state_ = paused ? RunState::kRunning : RunState::kPaused;
           }},
      {.id = "lock",
       .label = [](const BuildPage&) { return std::string("Lock"); },
       .shown = [](const BuildPage&) { return true; },
       .on = [](const BuildPage& page) { return page.locked_; },
       .press = [](BuildPage& page) { page.lock(!page.locked_); }},
      {.id = "copy-log",
       .label = [](const BuildPage&) { return std::string("Copy log"); },
       .shown = [](const BuildPage&) { return true; },
       .on = [](const BuildPage&) { return false; },
       .press =
           [](BuildPage& page) {
             page.note("copying the log...");
             page.controls_.copy_log();
           }},
      {.id = "copy-error",
       .label = [](const BuildPage&) { return std::string("Copy error"); },
       // Once the run is over: its block is whole then, and the row has room
       // on a phone without Stop and Pause.
       .shown =
           [](const BuildPage& page) {
             return page.state_ == RunState::kEnded &&
                    (page.error_seen_ || page.code_.value_or(0) != 0);
           },
       .on = [](const BuildPage&) { return false; },
       .press =
           [](BuildPage& page) {
             page.note("copying the error...");
             page.controls_.copy_error();
           }},
      {.id = "background",
       .label =
           [](const BuildPage& page) {
             return std::string(page.state_ == RunState::kEnded ? "Close"
                                                                : "Background");
           },
       .shown = [](const BuildPage&) { return true; },
       .on = [](const BuildPage&) { return false; },
       .press = [](BuildPage& page) { page.controls_.background(); }},
  });
  return kButtons;
}

BuildPage::~BuildPage() { controls_.closed(summary()); }

void BuildPage::append(std::string_view line) {
  view_.read(line);
  const std::optional<LineColor::Stamp> stamp = LineColor::split(line);
  error_seen_ =
      error_seen_ || LineColor::starts_error(stamp ? stamp->text : line);
}

void BuildPage::tick(std::int64_t elapsed) { view_.advance(elapsed); }

void BuildPage::ended(std::int64_t total, int code) {
  view_.close(total);
  total_ = total;
  code_ = code;
  state_ = RunState::kEnded;
}

std::string BuildPage::summary() const {
  return view_.summary(total_.value_or(view_.elapsed()));
}

void BuildPage::lock(bool on) {
  // Unlocked, the log stays where the last frame showed it (top_).
  locked_ = on;
}

std::vector<Control> BuildPage::controls() {
  std::vector<Control> shown;
  for (const Button& button : buttons()) {
    if (!button.shown(*this)) continue;
    shown.push_back(Control{
        .id = std::string(button.id),
        .label = button.label(*this),
        .press = [this, id = button.id] { press(id); },
    });
  }
  return shown;
}

void BuildPage::press(std::string_view id) {
  const auto buttons_now = buttons();
  const auto found = std::ranges::find(buttons_now, id, &Button::id);
  if (found != buttons_now.end() && found->shown(*this)) found->press(*this);
}

std::size_t BuildPage::columns() const {
  const std::size_t columns = span_of(box_.x_min, box_.x_max);
  return columns == 0 ? kFirstColumns : columns;
}

std::size_t BuildPage::height() const {
  const std::size_t height = span_of(box_.y_min, box_.y_max);
  return height == 0 ? kFirstHeight : height;
}

ftxui::Elements BuildPage::rows(std::size_t columns) const {
  ftxui::Elements all;
  for (const BuildView::Entry& entry : view_.entries()) {
    for (ftxui::Element& row :
         ScreenLook::rows(entry.pieces, entry.kind, entry.seconds, columns)) {
      all.push_back(std::move(row));
    }
  }
  return all;
}

bool BuildPage::scroll_event(const ftxui::Event& event) {
  const std::optional<ScrollCommand> command = ScrollPage::command_for(event);
  if (!command) return false;
  const auto page = static_cast<std::ptrdiff_t>(height());
  std::visit(
      Overloaded{
          [this](const ScrollLines& by) { scroll(by.lines); },
          [this, page](const ScrollPages& by) { scroll(by.pages * page); },
          [this](const ScrollHome&) {
            locked_ = false;
            top_ = 0;
          },
          [this](const ScrollEnd&) { lock(true); },
      },
      *command);
  return true;
}

void BuildPage::scroll(std::ptrdiff_t lines) {
  // Up while locked unlocks it; down at the end stays as it is.
  if (lines < 0) locked_ = false;
  if (locked_) return;
  const std::size_t shown = height();
  const std::size_t last = shown_rows_ > shown ? shown_rows_ - shown : 0;
  const std::ptrdiff_t moved = static_cast<std::ptrdiff_t>(top_) + lines;
  top_ = std::min(static_cast<std::size_t>(std::max<std::ptrdiff_t>(moved, 0)),
                  last);
}

ftxui::Component BuildPage::make() {
  ftxui::Components shown;
  for (const Button& button : buttons()) {
    ftxui::ButtonOption option;
    option.label = std::string(button.id);
    option.on_click = [this, id = button.id] { press(id); };
    option.transform = [this, &button](const ftxui::EntryState& state) {
      return ScreenLook::button(button.label(*this), state.focused,
                                button.on(*this));
    };
    shown.push_back(ftxui::Maybe(ftxui::Button(option), [this, &button] {
      return button.shown(*this);
    }));
  }
  ftxui::Component top = ftxui::Container::Horizontal(shown);
  ftxui::Component page = ftxui::Renderer(top, [this, top] {
    const std::size_t width = columns();
    ftxui::Elements all = rows(width);
    shown_rows_ = all.size();
    const std::size_t shown_height = height();
    const std::size_t last =
        all.size() > shown_height ? all.size() - shown_height : 0;
    // Locked, the end; unlocked, where it was left.
    top_ = locked_ ? last : std::min(top_, last);
    ftxui::Elements visible;
    for (std::size_t i = top_; i < std::min(all.size(), top_ + shown_height);
         ++i) {
      visible.push_back(std::move(all[i]));
    }
    const std::string floor =
        total_ ? view_.summary(*total_) : view_.floor(view_.elapsed());
    // In rows as the log's lines are: a file's path is longer than a phone's
    // line and has no space for a paragraph to break at.
    ftxui::Elements note;
    if (!note_.empty()) {
      note = ScreenLook::rows({{.part = LinePart::kText, .text = note_}},
                              LineColor::Kind::kPlain, 0, width);
    }
    ftxui::Elements buttons_row;
    buttons_row.push_back(top->Render());
    buttons_row.push_back(ftxui::filler());
    return ftxui::vbox({
        ftxui::hbox(std::move(buttons_row)),
        ftxui::vbox(std::move(note)),
        ftxui::separatorLight() | ScreenLook::hint(),
        ftxui::vbox(std::move(visible)) | ftxui::flex | ftxui::reflect(box_),
        ScreenLook::floor(floor),
    });
  });
  // The keys that move the log come before the buttons'; Left, Right and
  // Enter go on to them.
  return ftxui::CatchEvent(
      page, [this](const ftxui::Event& event) { return scroll_event(event); });
}

}  // namespace maestro
