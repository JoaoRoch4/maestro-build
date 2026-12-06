// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_WORKER_H
#define MAESTRO_WORKER_H

#include <PCH.h>

#include "options.h"
#include "process.h"
#include "target.h"

namespace maestro {

/**
 * What a build's options ask of the checks (py/'s CheckOptions): whether
 * they run, the readable outputs, and whether qmllint and pyright do.
 */
struct CheckWants {
  bool on = false; /**< --check or --check-only, not --no-check. */
  std::vector<std::string> outputs; /**< ast, ir, asm, in that order. */
  bool qml = true;    /**< Unless --check-only --only names no .qml. */
  bool python = true; /**< Unless --check-only --only names no .py. */

  static CheckWants of(const Options& options);
  bool operator==(const CheckWants&) const = default;
};

/**
 * Why the worker's steps ended early: a step that failed (its message), or
 * the run stopped (a SIGTERM to its group: Ctrl+C in the front, or maestro
 * stop).
 */
struct WorkerStop {
  bool interrupted = false;
  std::string message;
};

/**
 * The run itself (py/'s worker.py, in C++ since 2026-12-05): in native
 * Termux, in a session of its own, writing only its log. The battery,
 * free memory, the boost around the builds, every build, the checks, then
 * the signing and the install; each step is `maestro step …` (session.cpp),
 * run by the Runner with its lines in the log. The front started it with
 * `maestro step worker <the build's words> --native-rerun --run-log <log>`.
 */
class Worker : public MaestroBase {
 public:
  /**
   * The run options name (checked), its targets; maestro: this program,
   * for its steps; out: the run's log, stamped. interrupted: whether a
   * SIGTERM came, read between the steps.
   */
  Worker(
      Runner& runner, Options options, std::vector<Target> targets,
      std::filesystem::path maestro, bool on_pc, std::ostream& out,
      std::function<bool()> interrupted = [] { return false; });

  /** The steps the options ask, in order; why they stopped, if they did. */
  [[nodiscard]] std::expected<void, WorkerStop> steps();

  /**
   * Gradle's daemons and Kotlin's idle compile daemons a build here may
   * have started, stopped whatever the run's end (the user, 2026-11-25):
   * idle, they held their heaps, and Android's lmkd took Termux down.
   */
  void stop_daemons();

  /**
   * The environment the steps run in: GRADLE_OPTS (Gradle at info always,
   * --verbose's more), and on the phone Termux's PATH, rish's and the JDK
   * Gradle runs on (path, gradle_opts: the current ones; jdk: whether
   * Termux's openjdk-25 is there). Each as NAME and value.
   */
  static std::vector<std::pair<std::string, std::string>> environment(
      std::string_view gradle_opts, std::string_view path, bool verbose,
      bool on_pc, bool jdk);

  /** Termux's openjdk-25, which Gradle and androiddeployqt run on. */
  static std::filesystem::path jdk();

 private:
  // `maestro step <args…>`, its lines into the log; why it stopped the run.
  [[nodiscard]] std::expected<void, WorkerStop> step(
      std::vector<std::string> args);
  // The steps between the boost and the unboost.
  [[nodiscard]] std::expected<void, WorkerStop> boosted();
  [[nodiscard]] std::expected<void, WorkerStop> build(const Target& target);
  [[nodiscard]] std::expected<void, WorkerStop> lint(const Target& target);
  [[nodiscard]] std::expected<void, WorkerStop> install_all();
  [[nodiscard]] std::expected<void, WorkerStop> open_termux();

  Runner& runner_;
  Options options_;
  std::vector<Target> targets_;
  std::filesystem::path maestro_;
  bool on_pc_;
  std::ostream& out_;
  std::function<bool()> interrupted_;
  // Gradle's daemons stopped for the checks already, in this run.
  bool gradle_stopped_ = false;
};

/**
 * The worker as a process: off the terminal (stdin on /dev/null, stdout
 * and stderr into the log, a session of its own, whose group a stop
 * signals), a SIGTERM read as a stop, the environment, `<log>.pid` while
 * it runs, and "Done in …" at the end. Its exit code: 0, 1 when a step
 * failed, 130 when stopped.
 */
int run_worker(Runner& runner, const Options& options,
               std::vector<Target> targets, const std::filesystem::path& log,
               bool on_pc);

}  // namespace maestro

#endif  // MAESTRO_WORKER_H
