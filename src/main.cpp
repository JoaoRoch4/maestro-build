// SPDX-License-Identifier: BSD-3-Clause

// maestro: buildApk.py's arguments (letters, long names or words) and its
// own commands, several on one line; alone, the menu. Run from anywhere, it
// builds the last project it was pointed at (`change proj -C <folder>`
// changes it), and `again` runs the last build again. What isn't ported from
// buildapk/ yet, ./buildApk.py (the legacy build) runs with the same
// options.
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <expected>
#include <filesystem>
#include <format>
#include <optional>
#include <print>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "commands.h"
#include "menu.h"
#include "menu_model.h"
#include "options.h"
#include "process.h"
#include "project.h"
#include "settings.h"
#include "target.h"

namespace {

namespace fs = std::filesystem;
using maestro::Options;

constexpr std::string_view kTermuxPrefix = "/data/data/com.termux/files/usr";

// argparse's exit code for arguments it refuses; 130 for Ctrl+C in the menu.
constexpr int kRefused = 2;
constexpr int kInterrupted = 130;

// What maestro runs for the steps it hasn't ported, with --long options:
// buildApk.py's own interpreter line is `#!/usr/bin/env python3`, which
// Termux runs only through termux-exec, so python3 is named here.
constexpr std::string_view kLegacy = "./buildApk.py";

// common.py's on_pc(): no Termux under this (natively or in its Fedora
// container, which sees Termux's folders too) and no `native` to reach it.
bool on_pc() {
  std::error_code error;
  if (fs::is_directory(kTermuxPrefix, error)) return false;
  const char* path = std::getenv("PATH");
  std::string_view dirs = path == nullptr ? "" : path;
  while (!dirs.empty()) {
    const auto colon = dirs.find(':');
    const fs::path dir(dirs.substr(0, colon));
    if (fs::exists(dir / "native", error)) return false;
    if (colon == std::string_view::npos) break;
    dirs.remove_prefix(colon + 1);
  }
  return true;
}

// For tests/cli_drift.py: the table, one option a line, tab-separated.
void list_options() {
  for (const auto& spec : maestro::option_table()) {
    std::println(
        "{}\t{}\t{}\t{}\t{}\t{}",
        spec.letter == '\0' ? std::string() : std::string(1, spec.letter),
        spec.name, spec.alias, spec.takes_value ? 1 : 0, spec.metavar,
        spec.stage == maestro::Stage::kHidden ? 1 : 0);
  }
}

int fail(std::string_view message, int code = kRefused) {
  std::println(stderr, "maestro: error: {}", message);
  return code;
}

std::string home() {
  const char* value = std::getenv("HOME");
  return value == nullptr ? std::string() : std::string(value);
}

fs::path config_path() {
  return maestro::config_file(std::getenv("XDG_CONFIG_HOME"),
                              std::getenv("HOME"));
}

// For buildmcp: the presets these arguments build, on one line, or the rule
// they break (exit 2), the way it asked buildapk/cli.py until maestro.
int print_presets(std::span<const std::string> args) {
  auto parsed = maestro::parse_args(args);
  if (!parsed) return fail(parsed.error());
  const bool here_is_pc = on_pc();
  if (auto error = maestro::check(*parsed, here_is_pc)) return fail(*error);
  std::string line;
  for (const auto& target : maestro::targets_for(*parsed, here_is_pc)) {
    if (!line.empty()) line += ' ';
    line += target.preset;
  }
  std::println("{}", line);
  return 0;
}

class Maestro {
 public:
  Maestro() : here_is_pc_(on_pc()) {
    std::error_code error;
    start_ = fs::current_path(error);
  }

  int run(const maestro::Command& command) {
    return std::visit([this](const auto& it) { return run_one(it); }, command);
  }

  // The menu, its choices kept in the project's .maestro.yaml; the
  // arguments its button runs with, or nullopt for Ctrl+C.
  std::expected<std::optional<std::vector<std::string>>, std::string>
  from_menu() {
    auto project = enter_project();
    if (!project) return std::unexpected(project.error());
    auto settings = maestro::load_settings(maestro::kSettingsFile);
    if (!settings) {
      std::println(stderr, "maestro: {} (the menu starts empty)",
                   settings.error());
      settings = maestro::Settings{};
    }
    auto start = maestro::parse_args(settings->args);
    maestro::MenuModel model(start ? *start : Options{}, here_is_pc_);
    auto action = maestro::run_menu(model);
    if (!action) return std::nullopt;
    return model.args_for(*action);
  }

 private:
  // change proj: the project every run builds from now on, or which it is.
  int run_one(const maestro::ChangeProject& command) {
    const fs::path file = config_path();
    auto config = maestro::load_config(file);
    if (!config) return fail(config.error());
    if (!command.folder) {
      if (config->project.empty()) {
        std::println("no project yet: maestro change proj -C <folder>");
      } else {
        std::println("{}", config->project);
      }
      return 0;
    }
    auto project = maestro::resolve_project(*command.folder, start_, home(),
                                            fs::path(config->project));
    if (!project) return fail(project.error());
    config->project = project->string();
    if (auto saved = maestro::save_config(file, *config)) return fail(*saved);
    std::println("maestro: the project is {}", config->project);
    return 0;
  }

  // again: the last build, this project's (-C) or the last anywhere (-L).
  int run_one(const maestro::RepeatBuild& command) {
    if (command.which == maestro::Repeat::kLast) {
      const fs::path file = config_path();
      auto config = maestro::load_config(file);
      if (!config) return fail(config.error());
      if (config->last.project.empty()) {
        return fail("no build yet to repeat (maestro again -L)");
      }
      // The last build's project is the one it builds from now on.
      if (config->project != config->last.project) {
        config->project = config->last.project;
        if (auto saved = maestro::save_config(file, *config)) {
          return fail(*saved);
        }
        std::println("maestro: the project is {} again", config->project);
      }
      return build(config->last.args, /*repeated=*/true);
    }
    auto project = enter_project();
    if (!project) return fail(project.error());
    auto settings = maestro::load_settings(maestro::kSettingsFile);
    if (!settings) return fail(settings.error());
    if (settings->args.empty() && !fs::exists(maestro::kSettingsFile)) {
      return fail(std::format("no build yet in {} to repeat (maestro again -C)",
                              project->string()));
    }
    return build(settings->args, /*repeated=*/true);
  }

  int run_one(const maestro::Build& command) {
    return build(command.args, /*repeated=*/false);
  }

  int build(const std::vector<std::string>& args, bool repeated) {
    auto parsed = maestro::parse_args(args);
    if (!parsed) return fail(parsed.error());
    Options& options = *parsed;
    if (options.has("help")) {
      std::print("{}", maestro::help_text());
      return 0;
    }
    if (options.has("usage")) {
      std::print("{}", maestro::usage_text());
      return 0;
    }
    auto project = enter_project();
    if (!project) return fail(project.error());
    if (auto error = maestro::check(options, here_is_pc_)) return fail(*error);
    const std::vector<std::string> words = maestro::compose_args(options);
    if (repeated) {
      std::println("maestro: again: maestro {}",
                   words.empty() ? "build" : maestro::shell_join(words));
    }
    if (!options.has("stop") && !options.has("tail") &&
        !options.has("unfreeze")) {
      record(*project, words);
    }
    return legacy(options);
  }

  // Every build here and the last one anywhere, for again -C and -L.
  static void record(const fs::path& project,
                     const std::vector<std::string>& words) {
    auto settings = maestro::load_settings(maestro::kSettingsFile);
    if (settings) {
      settings->args = words;
      if (auto saved =
              maestro::save_settings(maestro::kSettingsFile, *settings)) {
        std::println(stderr, "maestro: {}", *saved);
      }
    }
    const fs::path file = config_path();
    auto config = maestro::load_config(file);
    if (!config) return;
    config->last = {.project = project.string(), .args = words};
    if (auto saved = maestro::save_config(file, *config)) {
      std::println(stderr, "maestro: {}", *saved);
    }
  }

  // The build steps aren't ported yet: ./buildApk.py runs them, with these
  // options as --long ones, in the project.
  static int legacy(const Options& options) {
    std::vector<std::string> argv = {"python3", std::string(kLegacy)};
    for (std::string& arg :
         maestro::compose_args(options, maestro::Spelling::kDashes)) {
      argv.push_back(std::move(arg));
    }
    std::println(stderr,
                 "maestro: {} (legacy: the build steps aren't ported "
                 "yet)",
                 maestro::shell_join(std::span(argv).subspan(1)));
    auto code = maestro::run_foreground(argv);
    if (!code) return fail(code.error());
    return *code;
  }

  // Goes to the project the run builds: MAESTRO_PROJECT's, for this run
  // alone (buildmcp builds the tree it lives in); else the remembered one,
  // or the first time the one around the folder maestro started in,
  // remembered from then on.
  std::expected<fs::path, std::string> enter_project() {
    const fs::path file = config_path();
    auto config = maestro::load_config(file);
    if (!config) return std::unexpected(config.error());
    fs::path project;
    const char* only = std::getenv("MAESTRO_PROJECT");
    if (only != nullptr && *only != '\0') {
      auto found = maestro::resolve_project(only, start_, home(),
                                            fs::path(config->project));
      if (!found) {
        return std::unexpected(
            std::format("MAESTRO_PROJECT: {}", found.error()));
      }
      project = *found;
    } else if (!config->project.empty()) {
      auto found = maestro::find_project(config->project);
      if (!found || *found != fs::path(config->project)) {
        return std::unexpected(
            std::format("the project {} is gone; maestro change proj -C "
                        "<folder> names another",
                        config->project));
      }
      project = *found;
    } else {
      auto found = maestro::find_project(start_);
      if (!found) {
        return std::unexpected(std::format(
            "{}; maestro change proj -C <folder> names one", found.error()));
      }
      project = *found;
      config->project = project.string();
      if (auto saved = maestro::save_config(file, *config)) {
        return std::unexpected(*saved);
      }
      std::println(
          "maestro: the project is {} from now on (maestro change proj -C "
          "<folder> changes it)",
          config->project);
    }
    std::error_code error;
    fs::current_path(project, error);
    if (error) {
      return std::unexpected(
          std::format("can't go to {}: {}", project.string(), error.message()));
    }
    return project;
  }

  bool here_is_pc_;
  fs::path start_;
};

int run_main(std::vector<std::string> args) {
  if (args.size() == 1 && args[0] == "--list-options") {
    list_options();
    return 0;
  }
  if (!args.empty() && args[0] == "--presets") {
    return print_presets(std::span(args).subspan(1));
  }
  Maestro runner;
  std::vector<maestro::Command> commands;
  if (args.empty()) {
    auto chosen = runner.from_menu();
    if (!chosen) return fail(chosen.error());
    if (!*chosen) return kInterrupted;
    commands.emplace_back(maestro::Build{**chosen});
  } else {
    auto line = maestro::parse_line(args);
    if (!line) return fail(line.error());
    commands = std::move(*line);
  }
  for (const maestro::Command& command : commands) {
    if (const int code = runner.run(command); code != 0) return code;
  }
  return 0;
}

}  // namespace

int main(int argc, char** argv) {
  try {
    return run_main(std::vector<std::string>(argv + 1, argv + argc));
  } catch (const std::exception& error) {
    std::fputs("maestro: error: ", stderr);
    std::fputs(error.what(), stderr);
    std::fputs("\n", stderr);
  } catch (...) {
    std::fputs("maestro: error: an unknown exception\n", stderr);
  }
  return 1;
}
