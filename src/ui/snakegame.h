// SPDX-License-Identifier: BSD-3-Clause

// A snake game to play while the build runs (the user, 2026-12-10: "uma aba
// com o jogo da snakeio enquanto compila"). This file is the game alone, no
// screen: the board, the snake, the food and the rules, so the tests play it
// move by move. SnakePage (snakepage.h) draws it and gives it the keys and
// the clock.
//
// The rules, in the genre's way: the snake moves one cell per beat; it
// turns with the arrows (never straight back onto itself); several pieces
// of food lie on the board at once, and eating one makes it longer (a
// pellet by one, a rarer gem by three) and a little faster; it ends when the
// head hits a wall or the body, or wins when it fills the board.

#ifndef MAESTRO_SNAKEGAME_H
#define MAESTRO_SNAKEGAME_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"

namespace maestro {

/** Where the snake goes. */
enum class Heading { kUp, kDown, kLeft, kRight };

/** A cell of the board: x from the left, y from the top, both from 0. */
struct Cell {
  int x = 0;
  int y = 0;
  bool operator==(const Cell&) const = default;
};

/** The kinds of food: what each is worth is in snakegame.cpp's table. */
enum class Food {
  kPellet, /**< Common: one cell longer. */
  kGem,    /**< Rare: three cells longer, more points. */
};

/** A piece of food on the board. */
struct Bite {
  Cell at;
  Food kind = Food::kPellet;
  bool operator==(const Bite&) const = default;
};

/** Where a game stands. */
enum class Phase {
  kPlaying, /**< The snake moves at every beat. */
  kPaused,  /**< Stopped until resumed. */
  kOver,    /**< It crashed, or filled the board (won()). */
};

/**
 * One game on a board width by height. The snake starts three cells long in
 * the middle, heading right, with the food already out. Nothing here knows
 * the time: step() is one beat, and interval() says how long the next one
 * should wait.
 */
class SnakeGame : public MaestroBase {
 public:
  /** The smallest board: smaller sizes are raised to it. */
  static constexpr int kMinWidth = 8;
  static constexpr int kMinHeight = 6;

  /** A board width by height; seed makes the food's places repeatable. */
  SnakeGame(int width, int height, std::uint32_t seed);

  /**
   * The snake will turn to heading at the next beats; up to two turns wait
   * (two quick keys make a U-turn), and a turn straight back or the same
   * way as the last is ignored.
   */
  void turn(Heading heading);
  /** One beat: the snake moves, eats, grows or crashes. Only while playing. */
  void step();
  /** Playing to paused and back; nothing once over. */
  void toggle_pause();
  /** Paused, if playing. */
  void pause();

  /** The food on the board now, replaced: for the tests and agents. */
  void set_food(std::vector<Bite> food);

  [[nodiscard]] int width() const { return width_; }
  [[nodiscard]] int height() const { return height_; }
  /** The snake, head first. */
  [[nodiscard]] const std::deque<Cell>& body() const MAESTRO_LIFETIMEBOUND {
    return body_;
  }
  [[nodiscard]] Cell head() const { return body_.front(); }
  [[nodiscard]] const std::vector<Bite>& food() const MAESTRO_LIFETIMEBOUND {
    return food_;
  }
  /** Where it is going now (the turns still waiting aside). */
  [[nodiscard]] Heading heading() const { return heading_; }
  [[nodiscard]] Phase phase() const { return phase_; }
  /** Over because the snake filled the board. */
  [[nodiscard]] bool won() const { return won_; }
  [[nodiscard]] int score() const { return score_; }
  /** How much food it has eaten. */
  [[nodiscard]] int eaten() const { return eaten_; }
  /** How long until the next beat: shorter as it eats. */
  [[nodiscard]] std::chrono::milliseconds interval() const;
  /** Whether the snake (head or body) is on cell. */
  [[nodiscard]] bool on_snake(Cell cell) const;
  /** The food on cell, if any. */
  [[nodiscard]] std::optional<Food> food_at(Cell cell) const;

 private:
  // The cell next to from, toward heading.
  static Cell ahead(Cell from, Heading heading);
  // Whether cell is off the board.
  [[nodiscard]] bool outside(Cell cell) const;
  // Food out until the board has its share (or no empty cell is left).
  void serve();

  int width_;
  int height_;
  std::mt19937 random_;
  std::deque<Cell> body_;
  std::vector<Bite> food_;
  Heading heading_ = Heading::kRight;
  // The turns still to take, the first next (two at most).
  std::deque<Heading> turns_;
  // Cells still to grow: the tail stays while this is above 0.
  int growing_ = 0;
  Phase phase_ = Phase::kPlaying;
  bool won_ = false;
  int score_ = 0;
  int eaten_ = 0;
};

}  // namespace maestro

#endif  // MAESTRO_SNAKEGAME_H
