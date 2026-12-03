// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "ui.h"

using maestro::ScriptedUi;
using maestro::TerminalUi;

namespace {

bool ready(const std::future<std::optional<std::size_t>>& answer) {
  return answer.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

}  // namespace

TEST_CASE("without a terminal nobody is asked, and nothing waits", "[ui]") {
  // ctest gives no terminal: as through `native` or buildmcp.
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
