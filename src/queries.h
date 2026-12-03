// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_QUERIES_H
#define MAESTRO_QUERIES_H

#include <PCH.h>

#include "host.h"
#include "reporter.h"

namespace maestro {

/**
 * The answers for other programs, never for the user: the option table and
 * what maestro/py's steps get (tests/cli_drift.py), and the presets a line
 * builds (buildmcp, which asked buildapk/cli.py until maestro).
 */
class Queries : public Reporter {
 public:
  /** The queries as host answers them (the presets differ on a PC). */
  explicit Queries(const Host& host) : on_pc_(host.on_pc()) {}

  /**
   * The answer when args ask one (--list-options, --presets …,
   * --steps-args …), printed: its exit code. nullopt when args are the
   * user's commands.
   */
  std::optional<int> answer(std::span<const std::string> args) const;

 private:
  // The table, one option a line, tab-separated; the last column says it's
  // maestro's own (maestro/py's steps never get it).
  static void list_options();
  // The presets these build options build, on one line, or the rule they
  // break (exit 2).
  int presets(std::span<const std::string> args) const;
  // What maestro/py's steps would get for these build options, one
  // argument a line (their parser must take them).
  static int steps_args(std::span<const std::string> args);

  bool on_pc_;
};

}  // namespace maestro

#endif  // MAESTRO_QUERIES_H
