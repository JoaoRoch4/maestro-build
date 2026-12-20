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

  /** A run whose worker still goes, as a new maestro opens it again. */
  struct Going {
    std::filesystem::path log;  /**< The run's log. */
    pid_t worker = 0;           /**< Its worker's pid. */
    /** The build's words the worker was given (parse_args() reads them). */
    std::vector<std::string> words;
    /** When the worker started (its pid file was written). */
    std::filesystem::file_time_type started;
  };
  /**
   * The newest run whose worker still goes, with what it takes to follow it
   * from another maestro (the user, 2026-12-20: "Se eu clico background e
   * depois digito maestro de novo, ele abre outro processo, ele tinha que
   * abrir o que já está aberto e retomar a compilação que já estava indo").
   */
  [[nodiscard]] std::optional<Going> going(
      CmdlineOf cmdline_of = &Runs::proc_cmdline) const;

  /**
   * The words a worker's cmdline (each argument ended by a NUL) was given
   * after `step worker`, without the front's marks (--native-rerun,
   * --run-log <log>); none when it isn't a worker's.
   */
  static std::vector<std::string> worker_words(std::string_view cmdline);

  /**
   * The exit code a worker's log says it ended with, from its last line:
   * "Done in" 0, "maestro: interrupted" 130, anything else 1 (worker.cpp
   * writes these as it ends).
   */
  static int ended_with(std::string_view log_text);
  /** ended_with() of a log file's last few KB (1 when it can't be read). */
  static int ended_with(const std::filesystem::path& log);

 private:
  std::filesystem::path logs_;
};

}  // namespace maestro

#endif  // MAESTRO_RUNS_H
