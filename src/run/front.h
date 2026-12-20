// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_FRONT_H
#define MAESTRO_FRONT_H

#include <PCH.h>

#include "options.h"
#include "phone.h"
#include "process.h"
#include "runs.h"
#include "target.h"

namespace maestro {

/**
 * A build as the user started it (py/'s front.py, in C++ since
 * 2026-12-05): the run's log started; what needs this terminal or this
 * side (pyright, the cloud's build by gh, adb with its port prompt); then
 * the worker (worker.h) in native Termux and a session of its own, its log
 * followed here, painted (LineColor), until it ends. The first Ctrl+C stops
 * the run (the boost undone), a second one, or --background, leaves it
 * going.
 */
class Front : public MaestroBase {
 public:
  /** Ctrl+C a second time, or --background: what stops it later. */
  static constexpr std::string_view kStopHint = "maestro stop stops it";

  /**
   * The run options name (checked), its targets; maestro: this program,
   * for its steps and the worker; access: where the worker runs (`native`
   * from the container); system: where this runs, in words; cmdline_of:
   * a pid's arguments, to tell another run's worker (the tests give
   * their own).
   */
  Front(Runner& runner, Options options, std::vector<Target> targets,
        std::filesystem::path maestro, PhoneAccess access,
        std::string_view system,
        Runs::CmdlineOf cmdline_of = &Runs::proc_cmdline);

  /** A worker started: its pid, the log it writes, where its lines start. */
  struct Started {
    pid_t worker = 0;
    std::filesystem::path log;
    std::uintmax_t offset = 0;
  };

  /** The run; its exit code (the worker's, when it was followed). */
  int launch(std::ostream& terminal);

  /**
   * launch()'s first half: the log, prepare() and the worker started; the
   * error is the exit code, its line said to terminal. A run whose worker
   * still goes in the project's logs/ (left in the background, or another
   * maestro's) refuses it with 2, before any log is written.
   */
  [[nodiscard]] std::expected<Started, int> start(std::ostream& terminal);
  /**
   * Resume (the user, 2026-12-09: "o pausar podia ser ele guarda o que já
   * foi compilado e depois volta usando o cache que já foi criado"): the
   * same worker again, on the paused run's log (it appends, its hours
   * counted from the run's start), without prepare(): ninja, ccache and
   * vcpkg take it from what the paused one built. paused must have ended.
   */
  [[nodiscard]] std::expected<Started, std::string> restart(
      const Started& paused);
  /**
   * launch()'s second half, once the worker was followed: code is its exit
   * (nullopt: left running, 130); the run's exit code, after --log's app
   * log.
   */
  int after(std::optional<int> code, const Started& started,
            std::ostream& terminal);
  /** Whether worker ended, and its code (reaped then: asked once). */
  [[nodiscard]] std::optional<int> exited(pid_t worker) {
    return runner_.exited(worker);
  }
  /**
   * Stops the run writing log: its pid file waited for (up to 10 s), then
   * its group (Runs::stop_worker()); whether it was found.
   */
  static bool stop(const std::filesystem::path& log);

  /**
   * What must happen here before the worker, its lines to out: pyright,
   * the cloud's build, and adb connected (its prompt on this terminal);
   * the error is the step that failed.
   */
  [[nodiscard]] std::expected<void, std::string> prepare(std::ostream& out);

  /** Whether prepare() connected adb, for --log after the run. */
  bool connected() const { return connected_; }

  /** How the worker starts, writing log. */
  std::vector<std::string> worker_command(
      const std::filesystem::path& log) const;

  /** The run's log: --log-file's, else a new one in logs/. */
  std::filesystem::path log_path(std::time_t now) const;

 private:
  // The worker's command for options, writing log.
  std::vector<std::string> worker_command(const std::filesystem::path& log,
                                          const Options& options) const;
  // `maestro step <args…>`.
  std::vector<std::string> step_command(std::vector<std::string> args) const;
  // The run's log from offset until the worker ends: its exit code, or
  // nullopt when a second Ctrl+C left it going.
  std::optional<int> follow(pid_t worker, const std::filesystem::path& log,
                            std::uintmax_t offset, std::ostream& terminal);
  // --log, after a worker that succeeded: the app's log.
  int follow_app(std::ostream& terminal);

  Runner& runner_;
  Options options_;
  std::vector<Target> targets_;
  std::filesystem::path maestro_;
  PhoneAccess access_;
  std::string system_;
  Runs::CmdlineOf cmdline_of_;
  bool connected_ = false;
};

}  // namespace maestro

#endif  // MAESTRO_FRONT_H
