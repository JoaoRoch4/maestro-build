// SPDX-License-Identifier: BSD-3-Clause

// The snake game: the rules move by move (SnakeGame), and its tab as a
// person plays it (SnakePage): keys, the clock that only beats while the
// game is played, the pause when the keys leave the tab, and the board on a
// phone's narrow screen.

#include <PCH.h>

#include "mainmenu.h"
#include "menu_model.h"
#include "options.h"
#include "shell.h"
#include "snakegame.h"
#include "snakepage.h"

using maestro::Bite;
using maestro::Cell;
using maestro::Food;
using maestro::Heading;
using maestro::NewGame;
using maestro::Phase;
using maestro::Shell;
using maestro::ShellHooks;
using maestro::SnakeGame;
using maestro::SnakePage;
using maestro::Steer;
using maestro::TogglePause;

namespace {

// A terminal width by height, no build running.
ShellHooks terminal_of(int width, int height) {
  return {
      .size =
          [width, height] {
            return ftxui::Dimensions{.dimx = width, .dimy = height};
          },
      .now = [] { return std::chrono::steady_clock::time_point{}; },
      .build_running = [] { return false; },
      .other_run = [] { return false; },
  };
}

// The page drawn on a screen width by height, as the loop does.
ftxui::Screen drawn(SnakePage& page, int width, int height) {
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(width),
                                      ftxui::Dimension::Fixed(height));
  ftxui::Render(screen, page.component()->Render());
  return screen;
}

// Whether any row of the screen has text.
bool shows(const ftxui::Screen& screen, std::string_view text) {
  for (int y = 0; y < screen.dimy(); ++y) {
    std::string row;
    for (int x = 0; x < screen.dimx(); ++x) {
      const std::string& cell = screen.CellAt(x, y).character;
      row += cell.empty() ? " " : cell;
    }
    if (row.contains(text)) return true;
  }
  return false;
}

// A page in a shell's tab, the keys on it, and the app's frame clock.
struct Playing {
  Shell shell{terminal_of(44, 30)};
  SnakePage* page = nullptr;
  std::chrono::steady_clock::time_point now{};

  // Frames until one beat of the game has passed: the snake moves once.
  void beat() {
    page->animate(now);
    now += page->game()->interval();
    page->animate(now);
  }

  Playing() {
    auto made = std::make_unique<SnakePage>(shell, 7);
    page = made.get();
    shell.open(std::move(made));
  }
};

}  // namespace

TEST_CASE("Snake: it starts in the middle, three long, with food out",
          "[snake]") {
  const SnakeGame game(20, 10, 1);
  CHECK(game.head() == Cell{.x = 10, .y = 5});
  CHECK(game.body().size() == 3);
  CHECK(game.heading() == Heading::kRight);
  CHECK(game.phase() == Phase::kPlaying);
  CHECK(game.food().size() >= 3);
  for (const Bite& bite : game.food()) CHECK_FALSE(game.on_snake(bite.at));
}

TEST_CASE("Snake: a board too small is raised to the smallest", "[snake]") {
  const SnakeGame game(2, 1, 1);
  CHECK(game.width() == SnakeGame::kMinWidth);
  CHECK(game.height() == SnakeGame::kMinHeight);
}

TEST_CASE("Snake: it moves a cell per beat and turns, never straight back",
          "[snake]") {
  SnakeGame game(20, 10, 1);
  game.set_food({});
  game.step();
  CHECK(game.head() == Cell{.x = 11, .y = 5});
  CHECK(game.body().size() == 3);
  // Straight back onto itself: ignored.
  game.turn(Heading::kLeft);
  game.step();
  CHECK(game.head() == Cell{.x = 12, .y = 5});
  // Two quick turns wait for their beats: a U-turn.
  game.turn(Heading::kDown);
  game.turn(Heading::kLeft);
  game.step();
  CHECK(game.head() == Cell{.x = 12, .y = 6});
  game.step();
  CHECK(game.head() == Cell{.x = 11, .y = 6});
  CHECK(game.heading() == Heading::kLeft);
}

TEST_CASE("Snake: food makes it longer and faster", "[snake]") {
  SnakeGame game(20, 10, 1);
  const auto slow = game.interval();
  game.set_food({Bite{.at = {.x = 11, .y = 5}, .kind = Food::kPellet},
                 Bite{.at = {.x = 12, .y = 5}, .kind = Food::kGem}});
  game.step();
  CHECK(game.score() == 1);
  CHECK(game.eaten() == 1);
  game.step();  // grows by the pellet, eats the gem
  CHECK(game.score() == 6);
  CHECK(game.body().size() == 4);
  for (int i = 0; i < 3; ++i) game.step();  // the gem's three cells
  CHECK(game.body().size() == 7);
  game.step();
  CHECK(game.body().size() == 7);
  CHECK(game.interval() < slow);
  // Eaten food comes back: the board keeps its share.
  CHECK(game.food().size() >= 3);
}

TEST_CASE("Snake: a wall ends it", "[snake]") {
  SnakeGame game(SnakeGame::kMinWidth, SnakeGame::kMinHeight, 1);
  game.set_food({});
  for (int i = 0; i < SnakeGame::kMinWidth; ++i) game.step();
  CHECK(game.phase() == Phase::kOver);
  CHECK_FALSE(game.won());
  // Over: nothing moves it.
  const Cell head = game.head();
  game.toggle_pause();
  game.step();
  CHECK(game.head() == head);
}

TEST_CASE("Snake: its own body ends it, but the tail's cell is free",
          "[snake]") {
  SnakeGame game(20, 10, 1);
  // Long enough to bite itself: five cells of food in a row.
  std::vector<Bite> food;
  for (int x = 11; x <= 15; ++x) {
    food.push_back(Bite{.at = {.x = x, .y = 5}, .kind = Food::kPellet});
  }
  game.set_food(food);
  for (int i = 0; i < 6; ++i) game.step();
  game.set_food({});
  REQUIRE(game.body().size() == 8);
  game.turn(Heading::kDown);
  game.turn(Heading::kLeft);
  game.step();
  game.step();
  game.turn(Heading::kUp);
  game.step();  // into its own body
  CHECK(game.phase() == Phase::kOver);

  // A square of four chasing its tail never crashes.
  SnakeGame square(20, 10, 1);
  square.set_food({Bite{.at = {.x = 11, .y = 5}, .kind = Food::kPellet}});
  square.step();
  square.step();  // four long now
  square.set_food({});
  REQUIRE(square.body().size() == 4);
  constexpr auto kLoop = std::to_array<Heading>(
      {Heading::kDown, Heading::kLeft, Heading::kUp, Heading::kRight});
  for (int lap = 0; lap < 3; ++lap) {
    for (const Heading heading : kLoop) {
      square.turn(heading);
      square.step();
    }
  }
  CHECK(square.phase() == Phase::kPlaying);
}

TEST_CASE("Snake: pause stops it and goes on", "[snake]") {
  SnakeGame game(20, 10, 1);
  game.set_food({});
  game.toggle_pause();
  CHECK(game.phase() == Phase::kPaused);
  game.step();
  CHECK(game.head() == Cell{.x = 10, .y = 5});
  game.toggle_pause();
  game.step();
  CHECK(game.head() == Cell{.x = 11, .y = 5});
}

TEST_CASE("Snake's tab: an arrow starts a game, the clock beats while played",
          "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  CHECK(page.game() == nullptr);
  CHECK_FALSE(page.animating());
  // The first frame sizes the board: 44 columns hold 21 cells of two.
  static_cast<void>(drawn(page, 44, 30));
  CHECK(page.component()->OnEvent(ftxui::Event::ArrowUp));
  REQUIRE(page.game() != nullptr);
  CHECK(page.game()->width() == 21);
  CHECK(page.animating());
  // A beat, with the keys on the tab: it moved up.
  const Cell head = page.game()->head();
  play.beat();
  CHECK(page.game()->head() == Cell{.x = head.x, .y = head.y - 1});
  // Space pauses: the clock sleeps.
  CHECK(page.component()->OnEvent(ftxui::Event::Character(' ')));
  CHECK(page.game()->phase() == Phase::kPaused);
  CHECK_FALSE(page.animating());
  // WASD steers too, and goes on.
  CHECK(page.component()->OnEvent(ftxui::Event::Character('a')));
  CHECK(page.game()->phase() == Phase::kPlaying);
  CHECK(page.animating());
}

TEST_CASE("Snake's tab: it pauses when the keys leave it", "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  page.apply(Steer{Heading::kUp});
  REQUIRE(page.game()->phase() == Phase::kPlaying);
  // Esc: the keys to the menu window.
  play.shell.apply(maestro::GoBack{});
  play.beat();
  CHECK(page.game()->phase() == Phase::kPaused);
  CHECK_FALSE(page.animating());
}

TEST_CASE("Snake's tab: Enter mid-game does nothing, after the end a new one",
          "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  page.apply(Steer{Heading::kUp});
  play.beat();
  const SnakeGame* first = page.game();
  const Cell head = first->head();
  page.apply(NewGame{});
  CHECK(page.game()->head() == head);
  // Up to the wall.
  for (int i = 0; i < 40 && page.game()->phase() == Phase::kPlaying; ++i) {
    play.beat();
  }
  REQUIRE(page.game()->phase() == Phase::kOver);
  CHECK_FALSE(page.animating());
  const int best = page.best();
  page.apply(NewGame{});
  CHECK(page.game()->phase() == Phase::kPlaying);
  CHECK(page.game()->body().size() == 3);
  CHECK(page.best() == best);
}

TEST_CASE("Snake's tab: the board fits a narrow screen", "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  CHECK(shows(drawn(page, 40, 20), "An arrow, Enter or a touch starts."));
  page.apply(TogglePause{});  // no game: nothing
  CHECK(page.game() == nullptr);
  page.apply(NewGame{});
  REQUIRE(page.game() != nullptr);
  CHECK(page.game()->width() * 2 + 2 <= 40);
  const ftxui::Screen screen = drawn(page, 40, 20);
  CHECK(shows(screen, "Score 0"));
  CHECK(shows(screen, "██"));
}

TEST_CASE("Snake's tab: the main menu opens it", "[snake]") {
  Shell shell(terminal_of(80, 24));
  maestro::MenuModel model(maestro::Options{}, false);
  shell.set_menu(std::make_unique<maestro::MainMenu>(shell, model));
  bool pressed = false;
  for (maestro::Control& control : shell.menu().controls()) {
    if (control.id != "snake") continue;
    control.press();
    pressed = true;
  }
  REQUIRE(pressed);
  REQUIRE(shell.active_tab() != nullptr);
  CHECK(shell.active_tab()->id() == "snake");
}

TEST_CASE(
    "Snake's tab: frames move it by the beat, and a late one catches up "
    "a little",
    "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  page.apply(Steer{Heading::kUp});
  const auto beat = page.game()->interval();
  const Cell head = page.game()->head();
  // The first frame of a game only starts its time.
  CHECK(page.animate(play.now));
  CHECK(page.game()->head() == head);
  // Frames at 60 per second: no move before a whole beat.
  play.now += std::chrono::milliseconds(16);
  CHECK(page.animate(play.now));
  CHECK(page.game()->head() == head);
  play.now += beat;
  page.animate(play.now);
  CHECK(page.game()->head() == Cell{.x = head.x, .y = head.y - 1});
  // A frame ten beats late (the phone slept): one move, not ten.
  play.now += beat * 10;
  page.animate(play.now);
  CHECK(page.game()->head() == Cell{.x = head.x, .y = head.y - 2});
}

namespace {

// Where text first shows on the screen: its column and row.
std::optional<std::pair<int, int>> where(const ftxui::Screen& screen,
                                         std::string_view text) {
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      if (screen.CellAt(x, y).character == text) return std::pair{x, y};
    }
  }
  return std::nullopt;
}

// A finger's touch at x, y.
ftxui::Event touch_at(int x, int y) {
  ftxui::Mouse mouse;
  mouse.button = ftxui::Mouse::Left;
  mouse.motion = ftxui::Mouse::Pressed;
  mouse.x = x;
  mouse.y = y;
  return ftxui::Event::Mouse("", mouse);
}

}  // namespace

TEST_CASE("Snake's tab: a cross of big arrows turns it by touch", "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  // A phone upright: the pad under the board.
  ftxui::Screen screen = drawn(page, 44, 40);
  const auto up = where(screen, "▲");
  const auto down = where(screen, "▼");
  const auto left = where(screen, "◀");
  const auto right = where(screen, "▶");
  const auto middle = where(screen, "●");
  REQUIRE(up);
  REQUIRE(down);
  REQUIRE(left);
  REQUIRE(right);
  REQUIRE(middle);
  // A cross: up over the middle over down, left and right beside it.
  CHECK(up->first == middle->first);
  CHECK(down->first == middle->first);
  CHECK(up->second < middle->second);
  CHECK(down->second > middle->second);
  CHECK(left->second == middle->second);
  CHECK(right->second == middle->second);
  CHECK(left->first < middle->first);
  CHECK(right->first > middle->first);
  // The board sits over the pad.
  CHECK(page.game() == nullptr);

  // The middle starts a game; a touch on a button's edge counts (it is big).
  CHECK(page.component()->OnEvent(touch_at(middle->first, middle->second)));
  REQUIRE(page.game() != nullptr);
  CHECK(page.game()->phase() == Phase::kPlaying);
  screen = drawn(page, 44, 40);
  CHECK(page.component()->OnEvent(touch_at(up->first - 3, up->second + 1)));
  const Cell head = page.game()->head();
  play.beat();
  CHECK(page.game()->head() == Cell{.x = head.x, .y = head.y - 1});
  CHECK(page.component()->OnEvent(touch_at(left->first, left->second)));
  play.beat();
  CHECK(page.game()->head() == Cell{.x = head.x - 1, .y = head.y - 1});
  // The middle again pauses.
  const auto pause = where(screen, "‖");
  REQUIRE(pause);
  CHECK(page.component()->OnEvent(touch_at(pause->first, pause->second)));
  CHECK(page.game()->phase() == Phase::kPaused);
  // Agents press the arrows by id.
  bool found = false;
  for (maestro::Control& control : page.controls()) {
    if (control.id != "snake-right") continue;
    control.press();
    found = true;
  }
  CHECK(found);
  CHECK(page.game()->phase() == Phase::kPlaying);
}

TEST_CASE("Snake's tab: lying down, the pad goes beside the board", "[snake]") {
  Playing play;
  SnakePage& page = *play.page;
  static_cast<void>(drawn(page, 100, 24));
  const ftxui::Screen screen = drawn(page, 100, 24);
  const auto up = where(screen, "▲");
  REQUIRE(up);
  CHECK(up->first > 60);
  page.apply(NewGame{});
  // The board keeps the rows: the pad isn't under it.
  CHECK(page.game()->height() >= 18);
}
