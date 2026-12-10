// SPDX-License-Identifier: BSD-3-Clause

#include "snakepage.h"

#include <PCH.h>

#include "keys.h"
#include "overloaded.h"
#include "screenlook.h"
#include "shell.h"

namespace maestro {

namespace {

// The game's keys (rule 11: a keymap, looked up).
constexpr auto kSnakeKeys = std::to_array<Binding<SnakeKey>>({
    {Key::kUp, Steer{Heading::kUp}},
    {Key::kDown, Steer{Heading::kDown}},
    {Key::kLeft, Steer{Heading::kLeft}},
    {Key::kRight, Steer{Heading::kRight}},
    {'w', Steer{Heading::kUp}},
    {'W', Steer{Heading::kUp}},
    {'s', Steer{Heading::kDown}},
    {'S', Steer{Heading::kDown}},
    {'a', Steer{Heading::kLeft}},
    {'A', Steer{Heading::kLeft}},
    {'d', Steer{Heading::kRight}},
    {'D', Steer{Heading::kRight}},
    {' ', TogglePause{}},
    {'p', TogglePause{}},
    {'P', TogglePause{}},
    {Key::kEnter, NewGame{}},
    {'r', NewGame{}},
    {'R', NewGame{}},
});

// How each thing on the board looks: two columns, one color.
struct Look {
  std::string_view glyph;
  Rgb rgb;
};

constexpr Look kHead{.glyph = "██", .rgb = {.r = 0x9c, .g = 0xf0, .b = 0x6c}};
constexpr Look kBody{.glyph = "▓▓", .rgb = {.r = 0x4c, .g = 0xb0, .b = 0x50}};
constexpr Look kCrashed{.glyph = "██",
                        .rgb = {.r = 0xf0, .g = 0x5a, .b = 0x4c}};

struct FoodLook {
  Food kind;
  Look look;
};

constexpr auto kFoodLooks = std::to_array<FoodLook>({
    {Food::kPellet, {.glyph = "()", .rgb = {.r = 0xf0, .g = 0xc8, .b = 0x40}}},
    {Food::kGem, {.glyph = "<>", .rgb = {.r = 0xd0, .g = 0x70, .b = 0xf0}}},
});

ftxui::Element drawn(const Look& look) {
  return ftxui::text(std::string(look.glyph)) |
         ftxui::color(ScreenLook::color(look.rgb));
}

// What is on a cell, top layer first (rule 11: a table, not a ladder): the
// head (red once crashed), the body, the food.
using Layer = std::optional<Look> (*)(const SnakeGame& game, Cell cell);

constexpr auto kLayers = std::to_array<Layer>({
    [](const SnakeGame& game, Cell cell) -> std::optional<Look> {
      if (cell != game.head()) return std::nullopt;
      const bool crashed = game.phase() == Phase::kOver && !game.won();
      return crashed ? kCrashed : kHead;
    },
    [](const SnakeGame& game, Cell cell) -> std::optional<Look> {
      if (!game.on_snake(cell)) return std::nullopt;
      return kBody;
    },
    [](const SnakeGame& game, Cell cell) -> std::optional<Look> {
      const std::optional<Food> food = game.food_at(cell);
      if (!food) return std::nullopt;
      return std::ranges::find(kFoodLooks, *food, &FoodLook::kind)->look;
    },
});

// The board's border and the header's and footer's lines, around the cells.
constexpr int kBorder = 2;
// Before the first frame, the area as a terminal's.
constexpr int kFirstColumns = 40;
constexpr int kFirstRows = 16;

// The pad: each button's place in the cross (row, column of a 3 by 3 grid),
// what it shows, and the key it is (none: the middle, press_middle()).
struct PadButton {
  std::string_view id;
  int row;
  int column;
  std::string_view label;
  std::optional<SnakeKey> key;
};

constexpr auto kPad = std::to_array<PadButton>({
    {"snake-up", 0, 1, "▲", Steer{Heading::kUp}},
    {"snake-left", 1, 0, "◀", Steer{Heading::kLeft}},
    {"snake-middle", 1, 1, "", std::nullopt},
    {"snake-right", 1, 2, "▶", Steer{Heading::kRight}},
    {"snake-down", 2, 1, "▼", Steer{Heading::kDown}},
});

// A button's inside: big enough for a thumb (a border around it).
constexpr int kPadWidth = 7;
constexpr int kPadHeight = 1;
// The pad's columns: three buttons and their borders.
constexpr int kPadColumns = 3 * (kPadWidth + 2);

// Beats a late frame may make up for at most.
constexpr int kCatchUp = 3;

// A box's columns or rows; 0 for one not laid out yet.
int span_of(int min, int max) { return max >= min ? max - min + 1 : 0; }

}  // namespace

// The page.

SnakePage::SnakePage(Shell& shell, std::uint32_t seed)
    : Page("snake", "Snake"), shell_(shell), seed_(seed) {}

const SnakeGame* SnakePage::game() const { return game_ ? &*game_ : nullptr; }

bool SnakePage::animating() const {
  return game_ && game_->phase() == Phase::kPlaying;
}

bool SnakePage::animate(std::chrono::steady_clock::time_point now) {
  if (!animating()) {
    moved_.reset();
    return false;
  }
  // The keys went elsewhere: nobody steers, so it waits.
  if (shell_.focused_page() != this) {
    game_->pause();
    moved_.reset();
    return false;
  }
  if (!moved_) moved_ = now;
  // A frame late by several beats (the phone slept) moves once, not all.
  if (now - *moved_ > kCatchUp * game_->interval()) {
    *moved_ = now - game_->interval();
  }
  while (animating() && now - *moved_ >= game_->interval()) {
    *moved_ += game_->interval();
    game_->step();
  }
  settle_score();
  return animating();
}

void SnakePage::apply(const SnakeKey& key) {
  std::visit(Overloaded{
                 [this](const Steer& steer) {
                   // The first arrow starts a game, heading its way.
                   if (!game_ || game_->phase() == Phase::kOver) start();
                   if (game_->phase() == Phase::kPaused) game_->toggle_pause();
                   game_->turn(steer.heading);
                 },
                 [this](const TogglePause&) {
                   if (game_) game_->toggle_pause();
                 },
                 [this](const NewGame&) {
                   // Enter mid-game does nothing: a slip shouldn't lose it.
                   if (!game_ || game_->phase() == Phase::kOver ||
                       game_->phase() == Phase::kPaused) {
                     start();
                   }
                 },
             },
             key);
}

std::optional<SnakeKey> SnakePage::key_of(const ftxui::Event& event) {
  const std::optional<KeyPress> press = press_of(event);
  if (!press) return std::nullopt;
  return lookup(kSnakeKeys, *press);
}

void SnakePage::start() {
  // Two columns per cell; the border takes a row and two columns each way.
  const int columns = span_of(area_.x_min, area_.x_max);
  const int rows = span_of(area_.y_min, area_.y_max);
  const int width = ((columns == 0 ? kFirstColumns : columns) - kBorder) / 2;
  const int height = (rows == 0 ? kFirstRows : rows) - kBorder;
  game_.emplace(width, height, seed_++);
}

void SnakePage::settle_score() {
  if (game_) best_ = std::max(best_, game_->score());
}

void SnakePage::press_middle() {
  if (!game_ || game_->phase() == Phase::kOver) {
    apply(NewGame{});
    return;
  }
  apply(TogglePause{});
}

std::vector<Control> SnakePage::controls() {
  std::vector<Control> shown;
  for (const PadButton& button : kPad) {
    if (!button.key) continue;
    shown.push_back(
        Control{.id = std::string(button.id),
                .label = std::string(button.label),
                .press = [this, key = *button.key] { apply(key); }});
  }
  shown.push_back(Control{.id = "snake-new",
                          .label = "New game",
                          .press = [this] { apply(NewGame{}); }});
  if (game_ && game_->phase() != Phase::kOver) {
    shown.push_back(
        Control{.id = "snake-pause",
                .label = game_->phase() == Phase::kPaused ? "Go on" : "Pause",
                .press = [this] { apply(TogglePause{}); }});
  }
  return shown;
}

bool SnakePage::on_event(const ftxui::Event& event) {
  if (event.is_mouse()) {
    // FTXUI's mouse() isn't const: a copy of the event gives it.
    ftxui::Event copy = event;
    const ftxui::Mouse mouse = copy.mouse();
    if (mouse.button != ftxui::Mouse::Left ||
        mouse.motion != ftxui::Mouse::Pressed) {
      return false;
    }
    return touch(mouse.x, mouse.y);
  }
  const std::optional<SnakeKey> key = key_of(event);
  if (!key) return false;
  apply(*key);
  return true;
}

bool SnakePage::touch(int x, int y) {
  for (std::size_t i = 0; i < kPad.size(); ++i) {
    if (!pad_boxes_[i].Contain(x, y)) continue;
    component()->TakeFocus();
    if (kPad[i].key) {
      apply(*kPad[i].key);
    } else {
      press_middle();
    }
    return true;
  }
  if (!area_.Contain(x, y)) return false;
  // The keys come here with the touch.
  component()->TakeFocus();
  if (!game_ || game_->phase() != Phase::kPlaying) {
    apply(game_ && game_->phase() == Phase::kPaused ? SnakeKey{TogglePause{}}
                                                    : SnakeKey{NewGame{}});
    return true;
  }
  // The touched cell against the head: a turn to the side it is on, across
  // the way the snake goes (along it, a touch means nothing).
  const int cell_x = (x - board_box_.x_min - 1) / 2;
  const int cell_y = y - board_box_.y_min - 1;
  const Cell head = game_->head();
  const bool across_x =
      game_->heading() == Heading::kUp || game_->heading() == Heading::kDown;
  const int by = across_x ? cell_x - head.x : cell_y - head.y;
  if (by == 0) return true;
  const Heading toward = across_x ? (by < 0 ? Heading::kLeft : Heading::kRight)
                                  : (by < 0 ? Heading::kUp : Heading::kDown);
  apply(Steer{toward});
  return true;
}

ftxui::Element SnakePage::header() const {
  const std::string best = std::format("Best {}", best_);
  if (!game_) return ftxui::text(best) | ftxui::bold;
  return ftxui::hbox({
      ftxui::text(std::format("Score {}", game_->score())) | ftxui::bold,
      ftxui::text("  "),
      ftxui::text(best),
      ftxui::text("  "),
      ftxui::text(std::format("Length {}", game_->body().size())) |
          ScreenLook::hint(),
  });
}

ftxui::Element SnakePage::footer() const {
  if (!game_) {
    return ftxui::paragraph("An arrow, Enter or a touch starts.") |
           ScreenLook::hint();
  }
  const auto said = [this]() -> std::string {
    switch (game_->phase()) {
      case Phase::kPlaying:
        return "Arrows/WASD turn · Space pause · Esc menu";
      case Phase::kPaused:
        return "Paused · Space or an arrow goes on · R new game";
      case Phase::kOver:
        return game_->won() ? "The board is yours! · Enter or R: again"
                            : "Game over · Enter or R: again";
    }
    return "";
  }();
  return ftxui::paragraph(said) | ScreenLook::hint();
}

ftxui::Element SnakePage::board() const {
  if (!game_) {
    return ftxui::vbox({
               ftxui::paragraph("Snake: eat to grow, and don't hit a wall or "
                                "yourself.") |
                   ftxui::center,
               ftxui::text(""),
               ftxui::hbox({drawn(kFoodLooks[0].look), ftxui::text(" +1   "),
                            drawn(kFoodLooks[1].look), ftxui::text(" +3")}) |
                   ftxui::center,
           }) |
           ftxui::center;
  }
  const SnakeGame& game = *game_;
  ftxui::Elements rows;
  for (int y = 0; y < game.height(); ++y) {
    ftxui::Elements cells;
    for (int x = 0; x < game.width(); ++x) {
      // The first layer with something on the cell draws it.
      const Cell cell{.x = x, .y = y};
      std::optional<Look> look;
      for (const auto& layer : kLayers) {
        if ((look = layer(game, cell))) break;
      }
      cells.push_back(look ? drawn(*look) : ftxui::text("  "));
    }
    rows.push_back(ftxui::hbox(std::move(cells)));
  }
  return ftxui::vbox(std::move(rows)) | ftxui::borderLight |
         ftxui::reflect(board_box_) | ftxui::center;
}

bool SnakePage::pad_beside() const {
  // Beside when the board keeps more room that way: a screen lying down.
  const int columns = span_of(page_box_.x_min, page_box_.x_max);
  const int rows = span_of(page_box_.y_min, page_box_.y_max);
  return columns - kPadColumns >= 2 * rows;
}

ftxui::Element SnakePage::pad() {
  const bool playing = game_ && game_->phase() == Phase::kPlaying;
  // Three rows of three cells; the corners are empty.
  std::array<ftxui::Elements, 3> rows;
  for (auto& row : rows) {
    for (int column = 0; column < 3; ++column) {
      row.push_back(ftxui::emptyElement() |
                    ftxui::size(ftxui::WIDTH, ftxui::EQUAL, kPadWidth + 2) |
                    ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kPadHeight + 2));
    }
  }
  for (std::size_t i = 0; i < kPad.size(); ++i) {
    const PadButton& button = kPad[i];
    const std::string label =
        button.key ? std::string(button.label) : (playing ? "‖" : "●");
    rows[static_cast<std::size_t>(button.row)]
        [static_cast<std::size_t>(button.column)] =
            ftxui::text(label) | ftxui::bold | ftxui::center |
            ftxui::size(ftxui::WIDTH, ftxui::EQUAL, kPadWidth) |
            ftxui::size(ftxui::HEIGHT, ftxui::EQUAL, kPadHeight) |
            ftxui::borderRounded | ftxui::reflect(pad_boxes_[i]);
  }
  ftxui::Elements lines;
  for (auto& row : rows) lines.push_back(ftxui::hbox(std::move(row)));
  return ftxui::vbox(std::move(lines)) | ftxui::center;
}

ftxui::Component SnakePage::make() {
  auto page = ftxui::Renderer([this] {
    ftxui::Element play = ftxui::vbox({
        header(),
        board() | ftxui::flex | ftxui::reflect(area_),
        footer(),
    });
    ftxui::Element shown =
        pad_beside() ? ftxui::hbox({std::move(play) | ftxui::flex, pad()})
                     : ftxui::vbox({std::move(play) | ftxui::flex, pad()});
    return shown | ftxui::reflect(page_box_);
  });
  return ftxui::CatchEvent(
      page, [this](const ftxui::Event& event) { return on_event(event); });
}

}  // namespace maestro
