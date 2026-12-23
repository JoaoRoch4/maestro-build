// SPDX-License-Identifier: BSD-3-Clause

// The build's options: the table, the parser (letters combine; one with a
// value goes last, as -xj2), the rules between them, the arguments the menu
// composes, and which of them are in C++ yet.

#ifndef MAESTRO_OPTIONS_H
#define MAESTRO_OPTIONS_H

#include <PCH.h>

#include "attributes.h"

namespace maestro {

/**
 * Which stage of the port from buildapk/ brings an option to C++
 * (docs/design.md): all of them are since 2026-12-05, and maestro never ran
 * ./buildApk.py (the user, 2026-12-01).
 */
enum class Stage {
  kOne = 1,   /**< The build, sign, install, open. */
  kTwo = 2,   /**< The checks and their outputs, the cloud, Gradle's verbose. */
  kThree = 3, /**< The phone's state: boost, free memory. */
  kOwn,       /**< maestro's own (-T): the steps have no such option. */
};

/** One option of the build, as the parser and the menu see it. */
struct OptionSpec {
  char letter;            /**< '\0' when it has only a long name. */
  std::string_view name;  /**< The long name, without "--". */
  std::string_view alias; /**< A second long name ("no-tail"), or empty. */
  bool takes_value;       /**< -j N, -P PORT, -o TEXT, -L FILE. */
  std::string_view metavar;
  std::string_view label; /**< One short line for the menu. */
  Stage stage;
};

/** Every option, in the menu's order and the "could match" lists'. */
std::span<const OptionSpec> option_table();

/** The option with this long name (or alias); nullptr when none. */
const OptionSpec* find_option(std::string_view name);

/** "-x/--max-optimization", as argparse names an option in its errors. */
std::string display_name(const OptionSpec& spec);

/**
 * The parsed command line: the flags on, and the values of the options
 * that take one (-o repeats; the others keep their last).
 */
class Options {
 public:
  bool has(std::string_view name) const;
  void set(std::string_view name, bool on = true);
  [[nodiscard]] std::optional<std::string> value(std::string_view name) const;
  std::vector<std::string> values(std::string_view name) const;
  void add_value(std::string_view name, std::string value);
  void clear_values(std::string_view name);

  [[nodiscard]] const std::set<std::string, std::less<>>& flags() const
      MAESTRO_LIFETIMEBOUND {
    return flags_;
  }

  bool operator==(const Options&) const = default;

 private:
  std::set<std::string, std::less<>> flags_;
  std::map<std::string, std::vector<std::string>, std::less<>> values_;
};

/**
 * The arguments as argparse reads them (long names by a unique prefix too),
 * plus words as CMake takes them: a long name without its dashes, whole or
 * by a unique prefix ("maestro -b max log"), its value after it or after
 * "=". The error is argparse's message, without its "usage:" lines.
 */
[[nodiscard]] std::expected<Options, std::string> parse_args(
    std::span<const std::string> args);

/**
 * How compose_args() writes an option: as a word (this program's, "max"),
 * or with its dashes ("--max-optimization"), which the worker gets.
 */
enum class Spelling { kWords, kDashes };

/**
 * The arguments that give these options back, in the table's order: each
 * flag's name, each value option's name and value (a pair per value); the
 * hidden ones left out.
 */
std::vector<std::string> compose_args(const Options& options,
                                      Spelling spelling = Spelling::kWords);

/**
 * What a build leaves for the next one (the menu's start, `again`): its
 * options without --clean, which is asked for one build. Remembered, it made
 * every later build start from nothing (the user, 2026-12-23: "toda vez que
 * eu vou compilar, ele compila do zero").
 */
[[nodiscard]] Options for_next_build(Options options);

/**
 * cli.py's CommandLine.check(): the first rule the options break, in its
 * words; nullopt when they go together. Like it, --preview turns --termux on.
 */
[[nodiscard]] std::optional<std::string> check(Options& options, bool on_pc);

/**
 * What the run's worker gets for the build these options name (Front):
 * their --long options, without maestro's own (-T), which the front runs
 * after it.
 */
std::vector<std::string> worker_args(const Options& options);

/** Arguments as one shell line, each quoted only when it needs to be. */
std::string shell_join(std::span<const std::string> args);

/** --usage (-e): cli.py's examples and letters, for this program. */
std::string usage_text();

/** --help (-h): every option with its line. */
std::string help_text();

/**
 * help adb: how maestro finds and reaches the phone, pairing, and what a
 * manual `adb connect` beside mDNS does (the user, 2026-12-07: "registra
 * isso no maestro help adb").
 */
std::string_view adb_help_text();

}  // namespace maestro

#endif  // MAESTRO_OPTIONS_H
