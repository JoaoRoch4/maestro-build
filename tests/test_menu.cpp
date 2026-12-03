// SPDX-License-Identifier: BSD-3-Clause

#include <unistd.h>

#include <catch2/catch_test_macros.hpp>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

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

TEST_CASE("the menu offers the options, not the buttons' nor buildApk's own",
          "[menu]") {
  MenuModel model(Options{}, false);
  for (const MenuEntry& entry : model.entries()) {
    CHECK(entry.spec->name != "help");
    CHECK(entry.spec->name != "tail");
    CHECK(entry.spec->name != "elf");
    CHECK(entry.spec->name != "native-rerun");
  }
  CHECK(model.entries()[index_of(model, "max-optimization")].label() ==
        "-x max-optimization");
  CHECK(model.entries()[index_of(model, "check")].label() ==
        "-C check (stage 2)");
  CHECK(model.entries()[index_of(model, "browsers-on")].label() ==
        "-w browsers-on (stage 3)");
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

TEST_CASE("toggling: on and off, but an option not ported only off", "[menu]") {
  MenuModel model(parsed({"-C"}), false);  // As if the file said so.
  const std::size_t check = index_of(model, "check");
  const std::size_t max = index_of(model, "max-optimization");
  CHECK(model.problem()->find("stage 2") != std::string::npos);
  CHECK(model.toggle(check));  // Off: allowed.
  CHECK_FALSE(model.entries()[check].checked);
  CHECK_FALSE(model.toggle(check));  // On again: refused.
  CHECK_FALSE(model.entries()[check].checked);
  CHECK(model.toggle(max));
  CHECK(model.entries()[max].checked);
  CHECK_FALSE(model.problem().has_value());
}

TEST_CASE("the problem: cli.py's rules and the values as the parser reads",
          "[menu]") {
  MenuModel model(Options{}, false);
  model.toggle(index_of(model, "termux"));
  model.toggle(index_of(model, "max-optimization"));
  model.toggle(index_of(model, "debuggable"));
  CHECK(model.problem()->starts_with("--debuggable is a Debug build"));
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
  CHECK_FALSE(model.args_for(MenuAction::kQuit).has_value());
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
