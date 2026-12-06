// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_MAESTRO_H
#define MAESTRO_MAESTRO_H

#include <PCH.h>

#include "reporter.h"

namespace maestro {

/**
 * The program: main.cpp's one instance (the user, 2026-12-01: "deixa o
 * main.cpp só com uma instância e chamada"). Its arguments are a query of
 * another program (Queries) or the user's commands (Session), each with its
 * own letters (the build's keep buildApk.py's names, renamed where they
 * became words); none, the menu. All of it is C++ since 2026-12-05: the
 * Python bridge (py/) is gone, and maestro never runs ./buildApk.py.
 */
class Maestro : public Reporter {
 public:
  /** Keeps argv; nothing that could throw happens before run(). */
  Maestro(int argc, char** argv) noexcept;

  /**
   * Everything: the exit code (2 for a refusal, 130 for Ctrl+C, the steps'
   * own). An exception ends it with 1 and its message.
   */
  int run() const noexcept;

 private:
  int run_args(std::vector<std::string> args) const;

  std::span<char*> argv_;
};

}  // namespace maestro

#endif  // MAESTRO_MAESTRO_H
