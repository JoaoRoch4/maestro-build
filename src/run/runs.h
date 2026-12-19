// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_RUNS_H
#define MAESTRO_RUNS_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * The runs in a project's logs/: following the newest one's log (maestro
 * tail) and stopping the newest one still going (maestro stop). In C++
 * (the user, 2026-12-01: "no final tudo tem que estar em C++ o máximo
 * possível"); the files are named as the worker (worker.h) names them.
 */
class Runs : public MaestroBase {
 public:
  /** The runs' folder, in the project: their logs and workers' pids. */
  static constexpr std::string_view kLogs = "logs";
  /**
   * The start of a run's files' names: its log
   * (`buildApk-<preset>-<date>.log`) and its worker's pid beside it
   * (`.pid`).
   */
  static constexpr std::string_view kPrefix = "buildApk-";

  /** The runs whose files are in logs. */
  explicit Runs(std::filesystem::path logs = kLogs);

  /**
   * The runs' files that end in suffix (".log", ".pid"), the newest first
   * (by their last change); none when there's no such folder.
   */
  std::vector<std::filesystem::path> files(std::string_view suffix) const;

  /** The newest run's log, if any. */
  std::optional<std::filesystem::path> newest_log() const;

  /**
   * The newest run that still has a worker, stopped (stop_worker()). Its
   * log, or nullopt when no run is going on.
   */
  std::optional<std::filesystem::path> stop_newest() const;

  /**
   * Whether a `/proc/<pid>/cmdline` (its arguments, each ended by a NUL) is
   * a run's worker's: one of its arguments is --native-rerun.
   */
  static bool is_worker(std::string_view cmdline);

  /**
   * Stops the run whose worker is pid with a SIGTERM to its process group,
   * while pid is still a worker: a .pid file a killed run left may name a
   * pid reused since. The worker leads a session of its own, so ninja, the
   * compilers and the check tools stop with it, and its handler undoes the
   * boost. Whether it was stopped.
   */
  static bool stop_worker(pid_t pid);

  /** A pid's arguments, each ended by a NUL ("" when it's gone). */
  using CmdlineOf = std::string (*)(pid_t pid);
  /** What `/proc/<pid>/cmdline` says. */
  static std::string proc_cmdline(pid_t pid);

  /**
   * The newest run whose worker still goes (one left in the background, or
   * another maestro's): its log; nullopt when none does. cmdline_of reads a
   * pid's arguments (the tests give their own).
   */
  [[nodiscard]] std::optional<std::filesystem::path> running(
      CmdlineOf cmdline_of = &Runs::proc_cmdline) const;

 private:
  std::filesystem::path logs_;
};

}  // namespace maestro

#endif  // MAESTRO_RUNS_H
