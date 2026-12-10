// SPDX-License-Identifier: BSD-3-Clause

#include "snakegame.h"

#include <PCH.h>

namespace maestro {

namespace {

// Each heading as a step on the board and the one straight back (rule 11: a
// table, not a ladder of ifs).
struct Way {
  Heading heading;
  int dx;
  int dy;
  Heading back;
};

constexpr auto kWays = std::to_array<Way>({
    {Heading::kUp, 0, -1, Heading::kDown},
    {Heading::kDown, 0, 1, Heading::kUp},
    {Heading::kLeft, -1, 0, Heading::kRight},
    {Heading::kRight, 1, 0, Heading::kLeft},
});

constexpr const Way& way_of(Heading heading) {
  return *std::ranges::find(kWays, heading, &Way::heading);
}

// What each food is worth: cells the snake grows and points.
struct Worth {
  Food kind;
  int grows;
  int points;
};

constexpr auto kWorths = std::to_array<Worth>({
    {Food::kPellet, 1, 1},
    {Food::kGem, 3, 5},
});

constexpr const Worth& worth_of(Food kind) {
  return *std::ranges::find(kWorths, kind, &Worth::kind);
}

// The snake's length at the start.
constexpr int kStartLength = 3;
// One piece of food in kGemOdds is a gem.
constexpr int kGemOdds = 8;
// Food out at once: kFoodBase, and one more for every kCellsPerFood cells of
// board, up to kFoodMost (the genre's board full of food).
constexpr std::size_t kFoodBase = 3;
constexpr int kCellsPerFood = 80;
constexpr std::size_t kFoodMost = 8;
// The beat: kSlowest at the start, kFaster less per piece eaten, never under
// kFastest.
constexpr auto kSlowest = std::chrono::milliseconds(200);
constexpr auto kFaster = std::chrono::milliseconds(4);
constexpr auto kFastest = std::chrono::milliseconds(70);
// Turns that may wait for their beats.
constexpr std::size_t kTurnsWaiting = 2;

}  // namespace

SnakeGame::SnakeGame(int width, int height, std::uint32_t seed)
    : width_(std::max(width, kMinWidth)),
      height_(std::max(height, kMinHeight)),
      random_(seed) {
  // In the middle, the head on the right, heading right.
  const Cell middle{.x = width_ / 2, .y = height_ / 2};
  for (int i = 0; i < kStartLength; ++i) {
    body_.push_back(Cell{.x = middle.x - i, .y = middle.y});
  }
  serve();
}

Cell SnakeGame::ahead(Cell from, Heading heading) {
  const Way& way = way_of(heading);
  return Cell{.x = from.x + way.dx, .y = from.y + way.dy};
}

bool SnakeGame::outside(Cell cell) const {
  return cell.x < 0 || cell.y < 0 || cell.x >= width_ || cell.y >= height_;
}

void SnakeGame::turn(Heading heading) {
  if (phase_ == Phase::kOver || turns_.size() >= kTurnsWaiting) return;
  // Against the last turn waiting, or the heading when none waits.
  const Heading last = turns_.empty() ? heading_ : turns_.back();
  if (heading == last || heading == way_of(last).back) return;
  turns_.push_back(heading);
}

void SnakeGame::step() {
  if (phase_ != Phase::kPlaying) return;
  if (!turns_.empty()) {
    heading_ = turns_.front();
    turns_.pop_front();
  }
  const Cell next = ahead(head(), heading_);
  // The tail moves away this beat unless the snake grows: the head may take
  // its cell.
  const bool tail_leaves = growing_ == 0;
  const auto body_end = tail_leaves ? std::prev(body_.end()) : body_.end();
  if (outside(next) || std::find(body_.begin(), body_end, next) != body_end) {
    phase_ = Phase::kOver;
    return;
  }
  body_.push_front(next);
  if (tail_leaves) {
    body_.pop_back();
  } else {
    --growing_;
  }
  const auto bitten = std::ranges::find(food_, next, &Bite::at);
  if (bitten != food_.end()) {
    const Worth& worth = worth_of(bitten->kind);
    growing_ += worth.grows;
    score_ += worth.points;
    ++eaten_;
    food_.erase(bitten);
  }
  serve();
  // No cell left free: the board is the snake's.
  if (static_cast<int>(body_.size()) >= width_ * height_) {
    won_ = true;
    phase_ = Phase::kOver;
  }
}

void SnakeGame::toggle_pause() {
  if (phase_ == Phase::kOver) return;
  phase_ = phase_ == Phase::kPlaying ? Phase::kPaused : Phase::kPlaying;
}

void SnakeGame::pause() {
  if (phase_ == Phase::kPlaying) phase_ = Phase::kPaused;
}

void SnakeGame::set_food(std::vector<Bite> food) { food_ = std::move(food); }

std::chrono::milliseconds SnakeGame::interval() const {
  return std::max(kFastest, kSlowest - kFaster * eaten_);
}

bool SnakeGame::on_snake(Cell cell) const {
  return std::ranges::find(body_, cell) != body_.end();
}

std::optional<Food> SnakeGame::food_at(Cell cell) const {
  const auto found = std::ranges::find(food_, cell, &Bite::at);
  if (found == food_.end()) return std::nullopt;
  return found->kind;
}

void SnakeGame::serve() {
  const std::size_t share = std::min(
      kFoodMost,
      kFoodBase + static_cast<std::size_t>(width_ * height_ / kCellsPerFood));
  if (food_.size() >= share) return;
  // The free cells, then as many picks among them as the share is short.
  std::vector<Cell> free;
  for (int y = 0; y < height_; ++y) {
    for (int x = 0; x < width_; ++x) {
      const Cell cell{.x = x, .y = y};
      if (!on_snake(cell) && !food_at(cell)) free.push_back(cell);
    }
  }
  while (food_.size() < share && !free.empty()) {
    std::uniform_int_distribution<std::size_t> pick(0, free.size() - 1);
    const std::size_t at = pick(random_);
    std::uniform_int_distribution<int> odds(1, kGemOdds);
    const Food kind = odds(random_) == 1 ? Food::kGem : Food::kPellet;
    food_.push_back(Bite{.at = free[at], .kind = kind});
    free[at] = free.back();
    free.pop_back();
  }
}

}  // namespace maestro
