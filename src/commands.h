// SPDX-License-Identifier: BSD-3-Clause

// maestro's command line as commands, several on one line (the user,
// 2026-12-01: "maestro A -argumentoA B -argb na mesma linha"), each with
// letters of its own ("pra cada palavra tem seus próprios -letra"): `-C` is
// a folder after change proj, this project after again, and --check in a
// build (build, or B for short).

#ifndef MAESTRO_COMMANDS_H
#define MAESTRO_COMMANDS_H

#include <expected>
#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace maestro {

/**
 * The project every run builds from now on. `change proj -C <folder>`, also
 * with -C glued to the folder, --directory or the folder alone; without one
 * it only shows the project.
 */
struct ChangeProject {
  std::optional<std::string> folder;

  bool operator==(const ChangeProject&) const = default;
};

/** Which build `again` runs again. */
enum class Repeat {
  kCurrent, /**< -C, current (the default): this project's last build. */
  kLast,    /**< -L, last: the last build anywhere, in its project. */
};

/** The last build again, its words as they ran (`maestro again`). */
struct RepeatBuild {
  Repeat which = Repeat::kCurrent;

  bool operator==(const RepeatBuild&) const = default;
};

/**
 * A build with buildApk.py's options, as parse_args() reads them: the
 * arguments up to the next command, after `build` (or `B`, the same) or with
 * no command word before them.
 */
struct Build {
  std::vector<std::string> args;

  bool operator==(const Build&) const = default;
};

using Command = std::variant<ChangeProject, RepeatBuild, Build>;

/**
 * The commands of one line, in order; each runs when the one before it
 * succeeded. The build's options at the start need no word ("maestro max
 * log"); after another command, each starts with its word (`build` or `B`,
 * `change`, `again`), and an argument that isn't its own is an error. A
 * command word ends a build's options, unless an option before it waits for
 * its value (`only B`). The error names the command and its usage.
 */
std::expected<std::vector<Command>, std::string> parse_line(
    std::span<const std::string> args);

}  // namespace maestro

#endif  // MAESTRO_COMMANDS_H
