// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SNAKEPAGE_H
#define MAESTRO_SNAKEPAGE_H

#include <PCH.h>

#include "maestrobase.h"
#include "page.h"
#include "snakegame.h"

namespace maestro {

class Shell;

/** An arrow (or W A S D): the snake turns. */
struct Steer {
  Heading heading;
};
/** Space or P: pause and go on. */
struct TogglePause {};
/** Enter or R: a new game (Enter only once one is over, or before any). */
struct NewGame {};

/** What a key does in the game's tab. */
using SnakeKey = std::variant<Steer, TogglePause, NewGame>;

/**
 * The snake game in a tab, to play while the build runs (the user,
 * 2026-12-10: "uma aba com o jogo da snakeio enquanto compila"). The build
 * is another process (the worker), so the game never slows it: the game
 * runs on the UI thread, moved by the app's frame clock (animate(), the user,
 * 2026-12-10: "um tique e um relógio interno, como se fosse um frame rate
 * mesmo, a 60 fps"), which it asks for frames only while it is played
 * (animating()).
 *
 * The board takes the tab's size when a game starts, two columns per cell
 * (a terminal's cell is about twice as tall as wide), so it fits a phone
 * held upright. A pad of four big arrows in a cross turns it by touch (the
 * user, 2026-12-10: "o swipe só no Termux só detecta para cima e para baixo
 * e as teclas são pequenas"), under the board or, on a wide screen, beside
 * it; its middle button pauses or starts. Keys: the arrows or W A S D turn,
 * Space or P pauses, Enter
 * or R starts again, Esc goes back to the menu; a touch beside the head
 * turns toward it. The game pauses by itself when the keys leave its tab
 * (Esc, another tab, a modal over it).
 */
class SnakePage : public Page {
 public:
  /** shell says who has the keys; seed places the first game's food. */
  explicit SnakePage(Shell& shell, std::uint32_t seed = std::random_device{}());

  /**
   * A frame of the clock, on the UI thread: the snake moves once for every
   * interval() passed since it last moved, or the game pauses when its tab
   * no longer has the keys.
   */
  bool animate(std::chrono::steady_clock::time_point now) override;
  /** Whether it needs frames now: only while a game is played. */
  [[nodiscard]] bool animating() const;
  /** A key as the keymap names it, for people and agents. */
  void apply(const SnakeKey& key);
  /** The game on the board; nullptr before the first. */
  [[nodiscard]] const SnakeGame* game() const;
  /** The best score since the tab opened. */
  [[nodiscard]] int best() const { return best_; }

  /** The key an event is in the game; nullopt for any other. */
  static std::optional<SnakeKey> key_of(const ftxui::Event& event);

  std::vector<Control> controls() override;

 protected:
  ftxui::Component make() override;

 private:
  // An event on the tab: a key of the game or a touch on the board.
  bool on_event(const ftxui::Event& event);
  // A touch at x, y (the screen's): a button of the pad, or on the board:
  // steer toward it, or start a game.
  bool touch(int x, int y);
  // The pad's middle button: pause and go on, or a new game.
  void press_middle();
  // The pad: four big arrows in a cross, the middle one between them.
  ftxui::Element pad();
  // Whether the pad goes beside the board (a wide screen) or under it.
  [[nodiscard]] bool pad_beside() const;
  // A new game, as big as the board's area in the last frame.
  void start();
  // The game ended: the best score kept.
  void settle_score();
  // What the tab shows.
  ftxui::Element board() const;
  ftxui::Element header() const;
  ftxui::Element footer() const;

  Shell& shell_;
  std::uint32_t seed_;
  std::optional<SnakeGame> game_;
  int best_ = 0;
  // The board's area in the last frame, and the board inside it.
  ftxui::Box area_;
  mutable ftxui::Box board_box_;
  // The whole tab, and each of the pad's buttons, in the last frame.
  ftxui::Box page_box_;
  std::array<ftxui::Box, 5> pad_boxes_{};
  // When the snake last moved; none until the first frame of a game.
  std::optional<std::chrono::steady_clock::time_point> moved_;
};

}  // namespace maestro

#endif  // MAESTRO_SNAKEPAGE_H
