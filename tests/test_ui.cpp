// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "menu_model.h"
#include "options.h"
#include "ui.h"

using maestro::MenuAction;
using maestro::MenuModel;
using maestro::Options;
using maestro::ScriptedUi;
using maestro::TerminalUi;

namespace {

bool ready(const std::future<std::optional<std::size_t>>& answer) {
  return answer.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

}  // namespace

TEST_CASE("without a terminal nobody is asked, and nothing waits", "[ui]") {
  // ctest gives no terminal: as through `native` or buildmcp. Run by hand
  // on one (or under lldb-dap, which gives a pty), there is nothing to see.
  if (isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1) {
    SKIP("a terminal is attached: this is the case without one");
  }
  TerminalUi ui;
  CHECK_FALSE(ui.interactive());
  auto answer = ui.ask("commit?", {"yes", "no"});
  REQUIRE(ready(answer));
  CHECK_FALSE(answer.get().has_value());
  // A status, a line, a program taking the terminal: none of them blocks.
  ui.status("building");
  ui.say("a line");
  ui.hand_over();
  ui.say("said while the program ran");
  ui.take_back();
  ui.status("");
  // Nor the menu: nobody to choose, so no choice, at once.
  MenuModel model(Options{}, /*on_pc=*/false);
  auto action = ui.menu(model);
  REQUIRE(action.wait_for(std::chrono::seconds(0)) ==
          std::future_status::ready);
  CHECK_FALSE(action.get().has_value());
}

TEST_CASE("the scripted menu chooses on the model it was given", "[ui]") {
  ScriptedUi ui(nullptr, [](MenuModel& model) -> std::optional<MenuAction> {
    model.toggle(0);
    return MenuAction::kBuild;
  });
  CHECK(ui.interactive());
  MenuModel model(Options{}, false);
  auto action = ui.menu(model);
  CHECK(action.get() == std::optional<MenuAction>{MenuAction::kBuild});
  CHECK(model.entries()[0].checked);
  CHECK(ui.questions() == std::vector<std::string>{"menu"});
  // Handing the terminal over and back, counted.
  ui.hand_over();
  ui.take_back();
  ui.take_back();
  CHECK(ui.handed_over() == 1);
}

TEST_CASE("the scripted one answers as told and keeps what it heard", "[ui]") {
  ScriptedUi ui([](const std::string& title) -> std::optional<std::size_t> {
    if (title == "push?") return 1;
    if (title == "out of range?") return 9;
    return std::nullopt;
  });
  CHECK(ui.interactive());
  auto pushed = ui.ask("push?", {"local", "cloud"});
  REQUIRE(ready(pushed));
  CHECK(pushed.get() == std::optional<std::size_t>{1});
  // An answer beyond the options is none.
  CHECK_FALSE(ui.ask("out of range?", {"a"}).get().has_value());
  CHECK_FALSE(ui.ask("other?", {"a"}).get().has_value());
  ui.say("done");
  ui.status("waiting");
  ui.status("");
  CHECK(ui.questions() ==
        std::vector<std::string>{"push?", "out of range?", "other?"});
  CHECK(ui.lines() == std::vector<std::string>{"done", "status: waiting"});

  ScriptedUi nobody;
  CHECK_FALSE(nobody.interactive());
  CHECK_FALSE(nobody.ask("x?", {"a"}).get().has_value());
}
