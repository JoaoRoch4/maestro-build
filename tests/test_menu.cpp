// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "menu_model.h"
#include "options.h"
#include "settings.h"

using namespace maestro;

namespace {

Options parsed(std::vector<std::string> args) {
  auto result = parse_args(args);
  INFO((result ? std::string() : result.error()));
  REQUIRE(result.has_value());
  return *result;
}

std::size_t index_of(const MenuModel& model, std::string_view name) {
  const auto& entries = model.entries();
  for (std::size_t i = 0; i < entries.size(); ++i) {
    if (entries[i].spec->name == name) return i;
  }
  FAIL("no entry " << name);
  return 0;
}

// A file of its own in the system's temp dir (the process and a count),
// removed at the end.
struct TempFile {
  TempFile() {
    static int count = 0;
    path = std::filesystem::temp_directory_path() /
           std::format("maestro-test-{}-{}.yaml", getpid(), ++count);
  }
  TempFile(const TempFile&) = delete;
  TempFile& operator=(const TempFile&) = delete;
  ~TempFile() {
    std::error_code error;
    std::filesystem::remove(path, error);
  }
  std::filesystem::path path;
};

}  // namespace

TEST_CASE("the menu offers every build option, the words are buttons",
          "[menu]") {
  MenuModel model(Options{}, false);
  CHECK(model.entries().size() == option_table().size());
  CHECK(model.entries()[index_of(model, "max-optimization")].label() ==
        "-x max-optimization");
  CHECK(model.entries()[index_of(model, "check")].label() == "-C check");
  CHECK(model.entries()[index_of(model, "test-after")].label() ==
        "-T test-after");
  CHECK(model.command_line() == "maestro");
  CHECK_FALSE(model.problem().has_value());
}

TEST_CASE("the menu starts from the saved choice, and gives it back",
          "[menu]") {
  MenuModel model(parsed({"max", "log", "jobs", "2"}), false);
  CHECK(model.entries()[index_of(model, "max-optimization")].checked);
  CHECK(model.entries()[index_of(model, "jobs")].value == "2");
  CHECK(model.args() ==
        std::vector<std::string>{"max-optimization", "log", "jobs", "2"});
  CHECK(model.command_line() == "maestro max-optimization log jobs 2");
}

TEST_CASE("toggling: on and off, whatever runs it", "[menu]") {
  // Every option is C++: every one is open.
  MenuModel model(parsed({"-C"}), false);  // As if the file said so.
  const std::size_t check = index_of(model, "check");
  CHECK_FALSE(model.problem().has_value());
  model.toggle(check);
  CHECK_FALSE(model.entries()[check].checked);
  model.toggle(check);
  CHECK(model.entries()[check].checked);
  CHECK(model.args() == std::vector<std::string>{"check"});
}

TEST_CASE("the problem: cli.py's rules and the values as the parser reads",
          "[menu]") {
  MenuModel model(Options{}, false);
  model.toggle(index_of(model, "preview"));
  model.toggle(index_of(model, "debuggable"));
  CHECK(model.problem()->starts_with("--preview is Termux:X11's quick"));
  model.toggle(index_of(model, "debuggable"));
  model.toggle(index_of(model, "preview"));
  // -x with -D is a queue since 2026-12-06, not a problem.
  model.toggle(index_of(model, "termux"));
  model.toggle(index_of(model, "max-optimization"));
  model.toggle(index_of(model, "debuggable"));
  CHECK_FALSE(model.problem().has_value());
  model.toggle(index_of(model, "debuggable"));
  model.toggle(index_of(model, "max-optimization"));
  CHECK_FALSE(model.problem().has_value());

  model.entries()[index_of(model, "jobs")].value = " x ";
  CHECK(*model.problem() == "argument -j/--jobs: invalid int value: 'x'");
  model.entries()[index_of(model, "jobs")].value = " 3 ";
  CHECK(model.args() == std::vector<std::string>{"termux", "jobs", "3"});
  CHECK_FALSE(model.problem().has_value());
}

TEST_CASE("the buttons' arguments", "[menu]") {
  MenuModel model(parsed({"max"}), false);
  CHECK(*model.args_for(MenuAction::kBuild) ==
        std::vector<std::string>{"max-optimization"});
  CHECK(*model.args_for(MenuAction::kTail) == std::vector<std::string>{"tail"});
  CHECK(*model.args_for(MenuAction::kStop) == std::vector<std::string>{"stop"});
  CHECK(*model.args_for(MenuAction::kUsage) ==
        std::vector<std::string>{"usage"});
  // The main menu's Build again / Retry: the last build's words, again.
  CHECK(*model.args_for(MenuAction::kAgain) ==
        std::vector<std::string>{"again"});
  CHECK_FALSE(model.args_for(MenuAction::kQuit).has_value());
}

// The Self tab's buttons (the user, 2026-12-10: "Adicione uma aba e as
// funçoes do maestro self e integralas no proprio console"): maestro self's
// words.
TEST_CASE("the Self tab's arguments", "[menu]") {
  MenuModel model(parsed({"max"}), false);
  using Words = std::vector<std::string>;
  CHECK(*model.args_for(MenuAction::kSelf) == Words{"self"});
  CHECK(*model.args_for(MenuAction::kSelfTest) == Words{"self", "test"});
  CHECK(*model.args_for(MenuAction::kSelfProot) ==
        Words{"self", "proot-fedora"});
  CHECK(*model.args_for(MenuAction::kSelfProotTest) ==
        Words{"self", "proot-fedora", "test"});
}

TEST_CASE("the entries set again from other options (Custom Build)", "[menu]") {
  MenuModel model(parsed({"max"}), /*on_pc=*/true);
  CHECK(model.on_pc());
  model.apply(parsed({"debuggable", "jobs", "2"}));
  // The words come in the menu's order, not in the order they were given.
  CHECK(model.args() == std::vector<std::string>{"jobs", "2", "debuggable"});
  // What isn't in them is cleared.
  CHECK_FALSE(model.entries()[index_of(model, "max-optimization")].checked);
}

TEST_CASE("the settings: none yet, saved and read back whole", "[settings]") {
  TempFile file;
  auto none = load_settings(file.path);
  REQUIRE(none.has_value());
  CHECK(*none == Settings{});

  const Settings saved{{"max-optimization", "jobs", "2"}, "40123"};
  CHECK_FALSE(save_settings(file.path, saved).has_value());
  auto read = load_settings(file.path);
  REQUIRE(read.has_value());
  CHECK(*read == saved);
  CHECK_FALSE(std::filesystem::exists(file.path.string() + ".new"));
}

TEST_CASE("the settings: a field missing takes its default, junk is an error",
          "[settings]") {
  TempFile file;
  std::ofstream(file.path) << "args: [log]\n";
  auto read = load_settings(file.path);
  REQUIRE(read.has_value());
  CHECK(read->args == std::vector<std::string>{"log"});
  CHECK(read->adb_port.empty());

  std::ofstream(file.path) << "args: [log\n";
  auto junk = load_settings(file.path);
  REQUIRE_FALSE(junk.has_value());
  CHECK(junk.error().starts_with(file.path.string()));
}
