// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_STEPS_H
#define MAESTRO_STEPS_H

#include <PCH.h>

#include "reporter.h"

namespace maestro {

/**
 * Where py/'s steps run: the Python 3.15 and its uv environment.
 *
 * The steps not in C++ yet are a uv project of maestro's own (py/, a copy of
 * OwlView's buildapk/ adapted), on Python 3.15: never ./buildApk.py nor the
 * system Python (the user, 2026-12-01: "se o maestro for chamar python que
 * seja um ambiente uv python3.15 próprio com código aqui").
 */
struct StepsPython {
  std::string python;      /**< uv's --python: a path, or "3.15" for uv. */
  std::string environment; /**< The environment's folder in py/. */
  bool downloads = true;   /**< Whether uv may download the Python. */

  bool operator==(const StepsPython&) const = default;
};

/**
 * The steps not in C++ yet, in a project: maestro's py/, on maestro's own
 * Python 3.15 through uv. A bridge only, as small as it can be: each stage
 * ported to C++ leaves it (the user, 2026-12-01: "no final tudo tem que
 * estar em C++ o máximo possível").
 */
class Steps : public Reporter {
 public:
  /**
   * Termux's Python 3.15: built from source with ~/llvm-22's clang, since
   * uv has none for Android.
   */
  static constexpr std::string_view kTermuxPython =
      "/data/data/com.termux/files/home/python-3.15/bin/python3.15";

  /**
   * The Python 3.15 for the steps. On Termux, its own build
   * (kTermuxPython), with no downloads; elsewhere uv's "3.15". override
   * (MAESTRO_PYTHON) names another when set. Each side has its own
   * environment, since the container and Termux see the same py/ and each
   * environment holds its own side's interpreter.
   */
  static StepsPython python_for(const char* override, bool termux);

  /**
   * Where the steps' code is: maestro-build's py/ (maestro_source()), or
   * override (MAESTRO_STEPS_HOME) when set. Never the project's: the steps
   * left the app's repository with maestro (2026-12-03).
   */
  static std::filesystem::path home_for(const char* override);

  /** The steps in home (a py/), run in project on where's Python. */
  /**
   * The steps in home (a py/), run in project on where's Python. maestro:
   * this program (self_path()), which the worker runs for the steps that
   * are C++ (`maestro step …`, through MAESTRO_BIN).
   */
  Steps(std::filesystem::path project, StepsPython where,
        std::filesystem::path home,
        std::filesystem::path maestro = self_path());

  /** This program's own path (/proc/self/exe), or "maestro" without one. */
  static std::filesystem::path self_path();

  /**
   * The command that runs them with args (their --long options) in the
   * project's root, which they take as theirs (main.py reads the cwd):
   * `env -C <project> UV_PROJECT_ENVIRONMENT=… MAESTRO_BIN=<maestro>
   * MAESTRO_PROJECT=<project> uv run --project <home> --python … python
   * <home>/main.py args…`: the worker's `maestro step` builds the same
   * project.
   */
  std::vector<std::string> command(std::span<const std::string> args) const;

  /**
   * Runs them with args on this terminal: their exit code, or maestro's
   * refusal when the Python isn't there or they couldn't start.
   */
  int run(std::span<const std::string> args) const;

 private:
  std::filesystem::path project_;
  StepsPython where_;
  std::filesystem::path home_;
  std::filesystem::path maestro_;
};

}  // namespace maestro

#endif  // MAESTRO_STEPS_H
