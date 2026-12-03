// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SESSION_H
#define MAESTRO_SESSION_H

#include <PCH.h>

#include "commands.h"
#include "host.h"
#include "reporter.h"

namespace maestro {

/**
 * The user's commands (commands.h), several on one line, each in the
 * project it builds: change proj, again, build and the words (help, usage,
 * tail, stop, unfreeze); none, the menu. Run from anywhere, it builds the
 * last project it was pointed at (`change proj -C <folder>` changes it),
 * and `again` runs the last build again.
 */
class Session : public Reporter {
 public:
  /** The commands, run where maestro started, on host. */
  explicit Session(Host host);

  /**
   * The commands of args one after another, until one fails: the exit code
   * of the last one run. With no args, the menu's.
   */
  int run_line(std::vector<std::string> args);

 private:
  int run(const Command& command);

  // The menu, its choices kept in the project's .maestro.yaml; the
  // arguments its button runs with, or nullopt for Ctrl+C.
  std::expected<std::optional<std::vector<std::string>>, std::string>
  from_menu();

  // change proj: the project every run builds from now on, or which it is.
  int run_one(const ChangeProject& command);
  // again: the last build, this project's (-C) or the last anywhere (-L).
  int run_one(const RepeatBuild& command);
  int run_one(const Build& command);
  // help and usage print; tail and stop are C++ (Runs), unfreeze is still
  // maestro/py's.
  int run_one(const Simple& command);

  int build(const std::vector<std::string>& args, bool repeated);
  // The newest run's log as it grows (tail -F), its lines painted on a
  // terminal (LineColor), until Ctrl+C, which ends the following and not the
  // run.
  int tail();
  // The newest run still going, stopped.
  static int stop();
  // Kotlin's compile daemons, stopped unless a Gradle build is running.
  static void stop_idle_kotlin();

  // Every build here and the last one anywhere, for again -C and -L.
  void record(const std::filesystem::path& project,
              const std::vector<std::string>& words) const;

  // What isn't C++ yet: maestro/py's steps (Steps), in the project, with
  // Kotlin's idle compile daemons stopped before and after (KotlinDaemons).
  int steps(const std::filesystem::path& project,
            std::span<const std::string> args) const;

  // Goes to the project the run builds: MAESTRO_PROJECT's, for this run
  // alone (buildmcp builds the tree it lives in); else the remembered one,
  // or the first time the one around the folder maestro started in,
  // remembered from then on.
  std::expected<std::filesystem::path, std::string> enter_project();

  Host host_;
  std::filesystem::path start_;
};

}  // namespace maestro

#endif  // MAESTRO_SESSION_H
