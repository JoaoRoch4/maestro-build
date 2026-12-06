// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_FRONT_H
#define MAESTRO_FRONT_H

#include <PCH.h>

#include "options.h"
#include "phone.h"
#include "process.h"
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
   * from the container); system: where this runs, in words.
   */
  Front(Runner& runner, Options options, std::vector<Target> targets,
        std::filesystem::path maestro, PhoneAccess access,
        std::string_view system);

  /** The run; its exit code (the worker's, when it was followed). */
  int launch(std::ostream& terminal);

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
  bool connected_ = false;
};

}  // namespace maestro

#endif  // MAESTRO_FRONT_H
