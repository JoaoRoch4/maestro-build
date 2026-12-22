// SPDX-License-Identifier: BSD-3-Clause

// Every interaction with the windows, walked (the user, 2026-12-18:
// "escrevendo mais testes, todas as possibilidades de interação com a
// interface e roda todos no DAP, no debugger, para resolver essas falhas de
// segmentação"): from the menu, and from a build's window, every control of
// the menu, the tab and the modal, every Shell command, every key, mouse
// clicks and wheels, and other terminal sizes. After each step the screen is
// drawn and the closed pages are destroyed, as the loop does; a step that
// touches freed memory dies here (under lldb-dap or a sanitizer, with its
// stack). Every sequence of two steps, then long random ones with a fixed
// seed (a failure prints the steps that lead to it).

#include <PCH.h>

#include "buildpage.h"
#include "docscontrol.h"
#include "mainmenu.h"
#include "menu_model.h"
#include "modal.h"
#include "options.h"
#include "palette.h"
#include "shell.h"
#include "welcomepage.h"

using maestro::BuildPage;
using maestro::Control;
using maestro::MainMenu;
using maestro::MenuModel;
using maestro::Options;
using maestro::PreviousBuild;
using maestro::Shell;
using maestro::ShellCommand;
using maestro::ShellHooks;

namespace fs = std::filesystem;

namespace {

// The settings the Options tab writes go to a folder of the test's own,
// and the theme its buttons choose (a global) is put back after: the tests
// after this one draw in the default theme.
class ConfigHome {
 public:
  ConfigHome()
      : path_(fs::temp_directory_path() /
              ("maestro-uiwalk-" + std::to_string(getpid()))),
        theme_(maestro::current_theme()) {
    fs::create_directories(path_);
    ::setenv("XDG_CONFIG_HOME", path_.c_str(), 1);
  }
  ConfigHome(const ConfigHome&) = delete;
  ConfigHome& operator=(const ConfigHome&) = delete;
  ~ConfigHome() {
    maestro::choose_theme(theme_);
    std::error_code error;
    fs::remove_all(path_, error);
  }

 private:
  fs::path path_;
  std::size_t theme_;
};

// The Doxygen host, as the menu's Docs drives it.
class FakeDocs : public maestro::DocsControl {
 public:
  [[nodiscard]] bool running() const override { return up_; }
  std::string open() override {
    up_ = true;
    return "serving";
  }
  std::string close() override {
    up_ = false;
    return "stopped";
  }

 private:
  bool up_ = false;
};

// The world the Shell asks: a size the walk changes, the time it moves on,
// and whether a build runs (the build page's, when there is one).
struct World {
  ftxui::Dimensions size{.dimx = 100, .dimy = 40};
  std::chrono::steady_clock::time_point now{};
  bool other_run = false;
  BuildPage* page = nullptr;
};

// The build's controls as BuildWindow is to its page: closed() forgets it.
class WindowControls : public maestro::BuildControls {
 public:
  explicit WindowControls(World& world) : world_(world) {}
  void stop() override {}
  void pause() override {}
  void resume() override {}
  void copy_log() override {}
  void copy_error() override {}
  void background() override {}
  void closed(std::string /*summary*/) override { world_.page = nullptr; }

 private:
  World& world_;
};

// One step: what it is ("menu", "tab", "modal", "cmd", "key", "click",
// "wheel", "size", "time") and which (a control's id, a number).
struct Step {
  std::string kind;
  std::string which;
};

std::string named(const std::vector<Step>& steps) {
  std::string text;
  for (const Step& step : steps) {
    text += std::format("{}{}:{}", text.empty() ? "" : " → ", step.kind,
                        step.which);
  }
  return text;
}

constexpr auto kCommands = std::to_array<std::string_view>(
    {"back", "exit", "other", "close", "next", "previous", "toggle",
     "focus-menu", "focus-tabs"});

ShellCommand command_of(std::string_view name) {
  static constexpr auto kMade = std::to_array<ShellCommand (*)()>({
      []() -> ShellCommand { return maestro::GoBack{}; },
      []() -> ShellCommand { return maestro::AskExit{}; },
      []() -> ShellCommand { return maestro::OtherWindow{}; },
      []() -> ShellCommand { return maestro::CloseTab{}; },
      []() -> ShellCommand { return maestro::NextTab{}; },
      []() -> ShellCommand { return maestro::PreviousTab{}; },
      []() -> ShellCommand { return maestro::ToggleMenu{}; },
      []() -> ShellCommand { return maestro::FocusMenu{}; },
      []() -> ShellCommand { return maestro::FocusTabs{}; },
  });
  const auto at = std::ranges::find(kCommands, name) - kCommands.begin();
  return kMade.at(static_cast<std::size_t>(at))();
}

const std::vector<ftxui::Event>& keys() {
  static const std::vector<ftxui::Event> kKeys = {
      ftxui::Event::ArrowUp,
      ftxui::Event::ArrowDown,
      ftxui::Event::ArrowLeft,
      ftxui::Event::ArrowRight,
      ftxui::Event::Return,
      ftxui::Event::Escape,
      ftxui::Event::Tab,
      ftxui::Event::TabReverse,
      ftxui::Event::Backspace,
      ftxui::Event::Delete,
      ftxui::Event::PageUp,
      ftxui::Event::PageDown,
      ftxui::Event::Home,
      ftxui::Event::End,
      ftxui::Event::CtrlC,
      ftxui::Event::CtrlX,
      ftxui::Event::Character(' '),
      ftxui::Event::Character('a'),
      ftxui::Event::Character('d'),
      ftxui::Event::Character('k'),
      ftxui::Event::Character('m'),
      ftxui::Event::Character('o'),
      ftxui::Event::Character('q'),
      ftxui::Event::Character('x'),
      ftxui::Event::Character('-'),
      ftxui::Event::Character('1'),
  };
  return kKeys;
}

constexpr auto kSizes = std::to_array<ftxui::Dimensions>({
    {.dimx = 100, .dimy = 40},  // a landscape terminal
    {.dimx = 45, .dimy = 70},   // the phone upright
    {.dimx = 20, .dimy = 8},    // too small for anything
    {.dimx = 180, .dimy = 50},  // a wide PC terminal
});

// A menu (and a welcome tab), or a build's window with its page.
enum class Start { kMenu, kBuildWindow };

// The windows, built as menu.cpp and buildwindow.cpp build them.
struct Windows {
  explicit Windows(Start start)
      : model(Options{}, true),
        controls(world),
        shell(ShellHooks{
            .size = [this] { return world.size; },
            .now = [this] { return world.now; },
            .build_running =
                [this] { return world.page != nullptr && world.page->busy(); },
            .other_run = [this] { return world.other_run; },
        }) {
    shell.set_menu(
        std::make_unique<MainMenu>(shell, model, PreviousBuild{}, &docs));
    if (start == Start::kMenu) {
      shell.open(std::make_unique<maestro::WelcomePage>());
      shell.apply(maestro::FocusMenu{});
      return;
    }
    auto page = std::make_unique<BuildPage>("pc-android-debug", controls);
    world.page = page.get();
    for (int i = 0; i < 60; ++i) {
      page->append(std::format("12:00:{:02}   0:{:02}  ==> step {}\n", i % 60,
                               i % 60, i));
    }
    page->tick(61);
    shell.open(std::move(page));
  }

  World world;
  ConfigHome home;
  FakeDocs docs;
  MenuModel model;
  WindowControls controls;
  Shell shell;
};

// The steps the windows offer now.
std::vector<Step> offered(Windows& windows) {
  std::vector<Step> steps;
  Shell& shell = windows.shell;
  for (const Control& control : shell.menu().controls()) {
    steps.push_back({"menu", control.id});
  }
  if (maestro::Page* tab = shell.active_tab()) {
    for (const Control& control : tab->controls()) {
      steps.push_back({"tab", control.id});
    }
  }
  if (maestro::Modal* modal = shell.modal()) {
    for (const Control& control : modal->controls()) {
      steps.push_back({"modal", control.id});
    }
  }
  for (std::string_view name : kCommands) {
    steps.push_back({"cmd", std::string(name)});
  }
  for (std::size_t i = 0; i < keys().size(); ++i) {
    steps.push_back({"key", std::to_string(i)});
  }
  for (std::size_t i = 0; i < kSizes.size(); ++i) {
    steps.push_back({"size", std::to_string(i)});
  }
  steps.push_back({"time", "6"});
  steps.push_back({"build-ends", ""});
  steps.push_back({"other-run", ""});
  return steps;
}

// Presses control id among controls; whether it was there.
bool press(std::vector<Control> controls, std::string_view id) {
  for (Control& control : controls) {
    if (control.id != id) continue;
    if (control.press) control.press();
    return true;
  }
  return false;
}

ftxui::Event mouse_at(int x, int y, ftxui::Mouse::Button button,
                      ftxui::Mouse::Motion motion) {
  ftxui::Mouse mouse;
  mouse.button = button;
  mouse.motion = motion;
  mouse.x = x;
  mouse.y = y;
  return ftxui::Event::Mouse("", mouse);
}

// Draws the windows at their size, as a frame of the loop.
void draw(Windows& windows) {
  const ftxui::Dimensions size = windows.world.size;
  auto screen = ftxui::Screen::Create(ftxui::Dimension::Fixed(size.dimx),
                                      ftxui::Dimension::Fixed(size.dimy));
  ftxui::Render(screen, windows.shell.root()->Render());
  static_cast<void>(screen.ToString());
}

// Takes one step; whether the windows are still up (not finished).
bool take(Windows& windows, const Step& step) {
  Shell& shell = windows.shell;
  const auto number = [&step] { return std::stoi(step.which); };
  using Do = void (*)(Windows&, const Step&, int);
  struct Kind {
    std::string_view name;
    Do run;
  };
  static constexpr auto kKinds = std::to_array<Kind>({
      {"menu",
       [](Windows& w, const Step& s, int) {
         static_cast<void>(press(w.shell.menu().controls(), s.which));
       }},
      {"tab",
       [](Windows& w, const Step& s, int) {
         if (maestro::Page* tab = w.shell.active_tab()) {
           static_cast<void>(press(tab->controls(), s.which));
         }
       }},
      {"modal",
       [](Windows& w, const Step& s, int) {
         if (maestro::Modal* modal = w.shell.modal()) {
           static_cast<void>(press(modal->controls(), s.which));
         }
       }},
      {"cmd", [](Windows& w, const Step& s,
                 int) { w.shell.apply(command_of(s.which)); }},
      {"key",
       [](Windows& w, const Step&, int n) {
         w.shell.root()->OnEvent(keys().at(static_cast<std::size_t>(n)));
       }},
      {"click",
       [](Windows& w, const Step&, int n) {
         const int x = n % w.world.size.dimx;
         const int y = (n / w.world.size.dimx) % w.world.size.dimy;
         w.shell.root()->OnEvent(
             mouse_at(x, y, ftxui::Mouse::Left, ftxui::Mouse::Pressed));
         w.shell.root()->OnEvent(
             mouse_at(x, y, ftxui::Mouse::Left, ftxui::Mouse::Released));
       }},
      {"wheel",
       [](Windows& w, const Step&, int n) {
         const int x = n % w.world.size.dimx;
         const int y = (n / w.world.size.dimx) % w.world.size.dimy;
         w.shell.root()->OnEvent(mouse_at(
             x, y, n % 2 == 0 ? ftxui::Mouse::WheelUp : ftxui::Mouse::WheelDown,
             ftxui::Mouse::Pressed));
       }},
      {"size",
       [](Windows& w, const Step&, int n) {
         w.world.size = kSizes.at(static_cast<std::size_t>(n));
       }},
      {"time", [](Windows& w, const Step&,
                  int n) { w.world.now += std::chrono::seconds(n); }},
      {"build-ends",
       [](Windows& w, const Step&, int) {
         if (w.world.page != nullptr) w.world.page->ended(65, 0);
       }},
      {"other-run", [](Windows& w, const Step&,
                       int) { w.world.other_run = !w.world.other_run; }},
  });
  const auto kind = std::ranges::find(kKinds, step.kind, &Kind::name);
  REQUIRE(kind != kKinds.end());
  const bool numbered =
      !step.which.empty() &&
      std::isdigit(static_cast<unsigned char>(step.which.front())) != 0;
  kind->run(windows, step, numbered ? number() : 0);
  // The loop: the frame, then the pages closed by the step go.
  if (!shell.done()) draw(windows);
  shell.settle();
  return !shell.done();
}

// Plays steps from start; the outcome, if they finished the windows.
std::optional<maestro::MenuAction> play(Start start,
                                        const std::vector<Step>& steps) {
  Windows windows(start);
  draw(windows);
  for (const Step& step : steps) {
    if (!take(windows, step)) break;
  }
  return windows.shell.outcome();
}

}  // namespace

TEST_CASE("every pair of steps, from the menu and from a build's window",
          "[uiwalk]") {
  for (const Start start : {Start::kMenu, Start::kBuildWindow}) {
    std::vector<Step> firsts;
    {
      Windows windows(start);
      firsts = offered(windows);
    }
    for (const Step& first : firsts) {
      std::vector<Step> seconds;
      {
        Windows windows(start);
        draw(windows);
        if (!take(windows, first)) continue;
        seconds = offered(windows);
      }
      for (const Step& second : seconds) {
        INFO(named({first, second}));
        static_cast<void>(play(start, {first, second}));
      }
    }
  }
}

TEST_CASE("long random walks, the same every run", "[uiwalk]") {
  std::mt19937 random(20261218);
  for (int walk = 0; walk < 400; ++walk) {
    const Start start = walk % 2 == 0 ? Start::kMenu : Start::kBuildWindow;
    Windows windows(start);
    draw(windows);
    std::vector<Step> steps;
    for (int i = 0; i < 40; ++i) {
      std::vector<Step> choices = offered(windows);
      const int pointer = static_cast<int>(random() % 4000);
      choices.push_back({"click", std::to_string(pointer)});
      choices.push_back({"wheel", std::to_string(pointer)});
      const Step step = choices[random() % choices.size()];
      steps.push_back(step);
      INFO(named(steps));
      if (!take(windows, step)) break;
    }
  }
}

TEST_CASE("a build's window: closing its ended tab, then every action",
          "[uiwalk]") {
  // The crash of 2026-12-18 (lldb-dap): the ended build's tab closed (C-x
  // k), then Build. Here the page's summary must still be readable from
  // the controls, and every menu action after it must not touch the page.
  for (const Step& last : {Step{"menu", "build"}, Step{"menu", "again"},
                           Step{"tab", "config-build"}, Step{"cmd", "exit"},
                           Step{"menu", "custom-build"}}) {
    INFO(last.kind << ":" << last.which);
    static_cast<void>(play(Start::kBuildWindow, {{"build-ends", ""},
                                                 {"cmd", "close"},
                                                 {"menu", "build-config"},
                                                 last}));
  }
}
