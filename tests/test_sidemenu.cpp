// SPDX-License-Identifier: BSD-3-Clause

// The menu window on the left (the user, 2026-12-10: "Eu quero o menu da
// lateral sempre ocupando 1/4 da tela na esquerda, com um botão para fechar
// ele e abrir, e que ele também tenha um scroll próprio"): a quarter of the
// width in both orientations, the ◀ / ▶ that closes and opens it, and the
// wheel that scrolls the list without moving its selection.

#include <PCH.h>

#include "listpage.h"
#include "screenlayout.h"
#include "scrollpage.h"
#include "shell.h"

using maestro::ListItem;
using maestro::ScreenLayout;
using maestro::Shell;
using maestro::ShellHooks;
using maestro::SubMenu;
using maestro::TextPage;
using maestro::ToggleMenu;
using maestro::Window;

namespace {

// The tests' clock: it moves only when a test moves it.
using Clock = std::shared_ptr<std::chrono::steady_clock::time_point>;

// A terminal of this size on clock (a still one by default), no build
// running.
ShellHooks sized(int columns, int rows,
                 Clock clock = std::make_shared<
                     std::chrono::steady_clock::time_point>()) {
  return {
      .size = [columns, rows] {
        return ftxui::Dimensions{.dimx = columns, .dimy = rows};
      },
      .now = [clock] { return *clock; },
      .build_running = [] { return false; },
      .other_run = [] { return false; },
  };
}

// Past the menu's slide.
void slide(const Clock& clock) { *clock += Shell::kMenuSlide; }

// A menu of count items, "Item 1" to "Item <count>".
std::unique_ptr<SubMenu> menu_of(int count) {
  std::vector<ListItem> items;
  for (int i = 1; i <= count; ++i) {
    items.push_back(ListItem::fixed(std::format("item-{}", i),
                                    std::format("Item {}", i), "tab", [] {}));
  }
  return std::make_unique<SubMenu>("main", "maestro", std::move(items));
}

// The shell drawn on a screen of its size.
ftxui::Screen draw(Shell& shell) {
  const ftxui::Dimensions size = shell.size();
  ftxui::Screen screen(size.dimx, size.dimy);
  ftxui::Render(screen, shell.root()->Render());
  return screen;
}

// The leftmost cell that shows glyph; nullopt when none does.
std::optional<std::pair<int, int>> find(const ftxui::Screen& screen,
                                        std::string_view glyph) {
  for (int y = 0; y < screen.dimy(); ++y) {
    for (int x = 0; x < screen.dimx(); ++x) {
      if (screen.PixelAt(x, y).character == glyph) return std::pair{x, y};
    }
  }
  return std::nullopt;
}

// Row y of the screen, as text.
std::string row(const ftxui::Screen& screen, int y) {
  std::string text;
  for (int x = 0; x < screen.dimx(); ++x) {
    // A cell nothing drew has no character: a blank.
    const std::string& cell = screen.PixelAt(x, y).character;
    text += cell.empty() ? std::string(" ") : cell;
  }
  return text;
}

// The column where text starts on the screen; -1 when it isn't there.
int column_of(const ftxui::Screen& screen, std::string_view text) {
  for (int y = 0; y < screen.dimy(); ++y) {
    const std::string line = row(screen, y);
    if (auto at = line.find(text); at != std::string::npos) {
      // Cells, not bytes: a border's glyph is three bytes of UTF-8.
      int cells = 0;
      for (std::size_t i = 0; i < at; ++i) {
        if ((static_cast<unsigned char>(line[i]) & 0xC0) != 0x80) ++cells;
      }
      return cells;
    }
  }
  return -1;
}

ftxui::Event mouse(ftxui::Mouse::Button button, int x, int y) {
  ftxui::Mouse at;
  at.button = button;
  at.motion = ftxui::Mouse::Pressed;
  at.x = x;
  at.y = y;
  return ftxui::Event::Mouse("", at);
}

}  // namespace

TEST_CASE("The menu window is a quarter of the terminal", "[sidemenu]") {
  CHECK(ScreenLayout::menu_width(80) == 20);
  CHECK(ScreenLayout::menu_width(44) == 11);
  CHECK(ScreenLayout::menu_width(160) == 40);
  // Never too narrow for a letter and the ◀.
  CHECK(ScreenLayout::menu_width(12) == ScreenLayout::kMinMenuWidth);
}

TEST_CASE("Upright too, the menu stands on the left beside the tab",
          "[sidemenu]") {
  Shell shell(sized(44, 20));
  shell.set_menu(menu_of(3));
  shell.open(std::make_unique<TextPage>("about", "About",
                                        std::vector<std::string>{"hello"}));
  const ftxui::Screen screen = draw(shell);
  // The menu's items in its quarter, the tab's text right of it.
  const int item = column_of(screen, "Item 1");
  REQUIRE(item >= 0);
  CHECK(item < ScreenLayout::menu_width(44));
  CHECK(column_of(screen, "hello") >= ScreenLayout::menu_width(44));
  // The ◀ that closes it, inside the quarter.
  const auto close = find(screen, "◀");
  REQUIRE(close);
  CHECK(close->first < ScreenLayout::menu_width(44));
}

TEST_CASE("Lying, the menu window is a quarter wide", "[sidemenu]") {
  Shell shell(sized(120, 30));
  shell.set_menu(menu_of(3));
  const ftxui::Screen screen = draw(shell);
  REQUIRE(column_of(screen, "Item 1") >= 0);
  CHECK(column_of(screen, "Item 1") < ScreenLayout::menu_width(120));
  CHECK(find(screen, "◀"));
}

TEST_CASE("◀ closes the menu and ▶ opens it again", "[sidemenu]") {
  auto clock = std::make_shared<std::chrono::steady_clock::time_point>();
  Shell shell(sized(44, 20, clock));
  shell.set_menu(menu_of(3));
  shell.open(std::make_unique<TextPage>("about", "About",
                                        std::vector<std::string>{"hello"}));
  shell.apply(maestro::FocusMenu{});

  // A touch on the ◀.
  auto close = find(draw(shell), "◀");
  REQUIRE(close);
  CHECK(shell.root()->OnEvent(
      mouse(ftxui::Mouse::Left, close->first, close->second)));
  CHECK_FALSE(shell.menu_open());
  CHECK(shell.focus() == Window::kTabs);
  slide(clock);
  ftxui::Screen closed = draw(shell);
  CHECK(column_of(closed, "Item 1") == -1);
  // The tab takes the whole width.
  CHECK(column_of(closed, "hello") < ScreenLayout::menu_width(44));

  // A touch on the ▶ brings it back, with the keys.
  auto open = find(closed, "▶");
  REQUIRE(open);
  CHECK(shell.root()->OnEvent(
      mouse(ftxui::Mouse::Left, open->first, open->second)));
  CHECK(shell.menu_open());
  CHECK(shell.focus() == Window::kMenu);
  slide(clock);
  CHECK(column_of(draw(shell), "Item 1") >= 0);
}

TEST_CASE("The menu slides shut and open, the clock ticking meanwhile",
          "[sidemenu]") {
  auto clock = std::make_shared<std::chrono::steady_clock::time_point>();
  Shell shell(sized(80, 20, clock));
  shell.set_menu(menu_of(3));
  const auto start = *clock;
  CHECK(shell.menu_width(start) == 20);
  CHECK_FALSE(shell.clock().wanted());

  shell.apply(ToggleMenu{});
  // Frames while it slides: the width goes down, never up.
  CHECK(shell.clock().wanted());
  int last = 20;
  for (auto at = start; at <= start + Shell::kMenuSlide;
       at += std::chrono::milliseconds(16)) {
    const int width = shell.menu_width(at);
    CHECK(width <= last);
    last = width;
  }
  CHECK(shell.menu_width(start + Shell::kMenuSlide / 2) < 20);
  CHECK(shell.menu_width(start + Shell::kMenuSlide / 2) > 0);
  slide(clock);
  CHECK(shell.menu_width(*clock) == 0);
  // At rest, the next frame stops the clock.
  draw(shell);
  CHECK_FALSE(shell.clock().wanted());

  // Reopened half-way back: it leaves from where it is.
  shell.apply(ToggleMenu{});
  const auto mid = *clock + Shell::kMenuSlide / 2;
  const int half = shell.menu_width(mid);
  CHECK(half > 0);
  *clock = mid;
  shell.apply(ToggleMenu{});
  CHECK(shell.menu_width(mid) == half);
}

TEST_CASE("C-x m toggles the menu; ← and Esc bring it back", "[sidemenu]") {
  Shell shell(sized(44, 20));
  shell.set_menu(menu_of(3));
  shell.open(std::make_unique<TextPage>("about", "About",
                                        std::vector<std::string>{"hello"}));
  const ftxui::Component root = shell.root();

  root->OnEvent(ftxui::Event::CtrlX);
  root->OnEvent(ftxui::Event::Character('m'));
  CHECK_FALSE(shell.menu_open());

  root->OnEvent(ftxui::Event::Escape);
  CHECK(shell.menu_open());
  CHECK(shell.focus() == Window::kMenu);

  shell.apply(ToggleMenu{});
  CHECK_FALSE(shell.menu_open());
  shell.apply(maestro::FocusMenu{});
  CHECK(shell.menu_open());
}

TEST_CASE("The wheel scrolls the menu and leaves its selection",
          "[sidemenu]") {
  Shell shell(sized(44, 12));
  shell.set_menu(menu_of(30));
  ftxui::Screen screen = draw(shell);
  CHECK(shell.menu().scroll_top() == 0);
  const int at = column_of(screen, "Item 1");
  REQUIRE(at >= 0);

  // The wheel over the list, three rows a turn.
  CHECK(shell.root()->OnEvent(mouse(ftxui::Mouse::WheelDown, at, 3)));
  screen = draw(shell);
  CHECK(shell.menu().scroll_top() == 3);
  CHECK(shell.root()->OnEvent(mouse(ftxui::Mouse::WheelDown, at, 3)));
  screen = draw(shell);
  CHECK(shell.menu().scroll_top() == 6);
  CHECK(column_of(screen, "Item 1 ") == -1);
  CHECK(column_of(screen, "Item 4") >= 0);

  // A key brings the selection (Item 2, row 2) back into sight.
  shell.root()->OnEvent(ftxui::Event::ArrowDown);
  screen = draw(shell);
  CHECK(shell.menu().scroll_top() == 2);

  // Never past the last row: 59 rows (30 items, a blank between each), 9
  // in view (12, less the title, the rule and the keys' line).
  for (int i = 0; i < 40; ++i) shell.menu().scroll_by(3);
  screen = draw(shell);
  CHECK(shell.menu().scroll_top() == 50);
  CHECK(column_of(screen, "Item 30") >= 0);
}

TEST_CASE("The wheel over the tab doesn't scroll the menu", "[sidemenu]") {
  Shell shell(sized(44, 12));
  shell.set_menu(menu_of(30));
  shell.open(std::make_unique<TextPage>("about", "About",
                                        std::vector<std::string>{"hello"}));
  draw(shell);
  shell.root()->OnEvent(mouse(ftxui::Mouse::WheelDown, 40, 5));
  draw(shell);
  CHECK(shell.menu().scroll_top() == 0);
}

TEST_CASE("A long label wraps in the narrow menu", "[sidemenu]") {
  Shell shell(sized(44, 20));
  std::vector<ListItem> items;
  items.push_back(ListItem::fixed("custom", "Custom Build", "modal", [] {}));
  shell.set_menu(std::make_unique<SubMenu>("main", "maestro", std::move(items)));
  const ftxui::Screen screen = draw(shell);
  // Both words, one under the other, inside the quarter.
  const int custom = column_of(screen, "Custom");
  const int build = column_of(screen, "Build");
  REQUIRE(custom >= 0);
  REQUIRE(build >= 0);
  CHECK(custom < ScreenLayout::menu_width(44));
  CHECK(build < ScreenLayout::menu_width(44));
}

TEST_CASE("A tab's ❌ closes it; the one shown stays", "[sidemenu]") {
  Shell shell(sized(80, 20));
  shell.set_menu(menu_of(3));
  shell.open(std::make_unique<TextPage>("one", "One",
                                        std::vector<std::string>{"first"}));
  shell.open(std::make_unique<TextPage>("two", "Two",
                                        std::vector<std::string>{"second"}));
  REQUIRE(shell.tabs().size() == 2);
  CHECK(shell.active_tab()->id() == "two");

  // The first ❌ is One's: a touch closes One, Two stays shown.
  auto close = find(draw(shell), Shell::kCloseMark);
  REQUIRE(close);
  CHECK(shell.root()->OnEvent(
      mouse(ftxui::Mouse::Left, close->first, close->second)));
  shell.settle();
  REQUIRE(shell.tabs().size() == 1);
  CHECK(shell.active_tab()->id() == "two");

  // The last one: no tab, the menu has the keys.
  close = find(draw(shell), Shell::kCloseMark);
  REQUIRE(close);
  shell.root()->OnEvent(mouse(ftxui::Mouse::Left, close->first, close->second));
  CHECK(shell.tabs().empty());
  CHECK(shell.focus() == Window::kMenu);
  CHECK_FALSE(find(draw(shell), Shell::kCloseMark));
}
