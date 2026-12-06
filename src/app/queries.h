// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_QUERIES_H
#define MAESTRO_QUERIES_H

#include <PCH.h>

#include "host.h"
#include "reporter.h"

namespace maestro {

/**
 * The answers for other programs, never for the user: the option table,
 * and the presets a line builds (buildmcp, which asked buildapk/cli.py
 * until maestro).
 */
class Queries : public Reporter {
 public:
  /** The queries as host answers them (the presets differ on a PC). */
  explicit Queries(const Host& host) : on_pc_(host.on_pc()) {}

  /**
   * The answer when args ask one (--list-options, --presets …), printed: its
   * exit code. nullopt when args are the user's commands.
   */
  std::optional<int> answer(std::span<const std::string> args) const;

 private:
  // The table, one option a line, tab-separated; the last column says it's
  // maestro's own (the worker never gets it).
  static void list_options();
  // The presets these build options build, on one line, or the rule they
  // break (exit 2).
  int presets(std::span<const std::string> args) const;

  bool on_pc_;
};

}  // namespace maestro

#endif  // MAESTRO_QUERIES_H
