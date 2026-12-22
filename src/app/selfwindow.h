// SPDX-License-Identifier: BSD-3-Clause

// `maestro self` in the app's windows (the user, 2026-12-10: "Adicione uma
// aba e as funçoes do maestro self e integralas no proprio console"): the
// menu's Self tab, or `maestro self` on a terminal, starts maestro's own
// build as a process of its own, and the build's window follows its log,
// with Stop, Pause and Lock.

#ifndef MAESTRO_SELFWINDOW_H
#define MAESTRO_SELFWINDOW_H

#include <PCH.h>

#include "buildwindow.h"
#include "process.h"

namespace maestro {

/**
 * `maestro self …` started by itself on a log the window chose (`--log
 * <file>`, which SelfBuild appends to): its words, as `maestro self` takes
 * them (test, proot-fedora), and this program. Also a TypeScript project's
 * build (build_of(): `maestro B -L <file>`, which NpmBuild appends to).
 */
class SelfRun : public WindowRun {
 public:
  /** maestro: this program; words: what follows `self`. */
  SelfRun(Runner& runner, const std::filesystem::path& maestro,
          std::vector<std::string> words);

  /**
   * `maestro B -L <log>` in a TypeScript project (npmbuild.h): its build,
   * check and deploy, in the window like a self build.
   */
  [[nodiscard]] static SelfRun build_of(Runner& runner,
                                        const std::filesystem::path& maestro);

  /** `maestro libs <name> --log <log>`: a library compiled (librarybuild.h). */
  [[nodiscard]] static SelfRun libs_of(Runner& runner,
                                       const std::filesystem::path& maestro,
                                       const std::string& name);

  /** The command that writes log: `<maestro> self <words…> --log <log>`. */
  [[nodiscard]] std::vector<std::string> command(
      const std::filesystem::path& log) const;
  /**
   * Started on log, in a session of its own (Runner::start()), its lines
   * from where the log ends now.
   */
  [[nodiscard]] std::expected<Front::Started, std::string> start(
      const std::filesystem::path& log);

  [[nodiscard]] std::optional<int> exited(pid_t worker) override {
    return runner_.exited(worker);
  }
  /** Its group (the self build and the cmake, ninja and clang under it). */
  void stop(const Front::Started& run) override;
  /** The same build again on its log: what was built stays (ninja). */
  [[nodiscard]] std::expected<Front::Started, std::string> restart(
      const Front::Started& first) override {
    return start(first.log);
  }

 private:
  /** head: the command before its log option; log_option: --log or -L. */
  SelfRun(Runner& runner, std::vector<std::string> head,
          std::string log_option);

  Runner& runner_;
  std::vector<std::string> head_;
  std::string log_option_;
};

}  // namespace maestro

#endif  // MAESTRO_SELFWINDOW_H
