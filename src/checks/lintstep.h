// SPDX-License-Identifier: BSD-3-Clause

// The step lint: qmllint, the C++ checks and outputs, and Doxygen on the
// build just made; and pyright, the front's (checks/lint.py, qmllint.py and
// pyright.py, in C++).

#ifndef MAESTRO_LINTSTEP_H
#define MAESTRO_LINTSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"

namespace maestro {

/** What `maestro step lint` is asked (checks/options.py decides it). */
struct LintRequest {
  bool check = false;               /**< The checks run (--check). */
  bool qml = false;                 /**< qmllint too (--qml). */
  std::vector<std::string> outputs; /**< ast, ir, asm. */
  bool doc = false;                 /**< Doxygen (--doc). */
  std::vector<std::string> only;    /**< --only TEXT, each. */
  bool only_checks = false;         /**< --only narrows the checks too. */
  std::optional<int> jobs;          /**< Else by the free memory. */

  bool operator==(const LintRequest&) const = default;
};

/**
 * The checks on the build just made: qmllint, then the C++ ones; a finding
 * stops the run before anything is installed. --ast, --ir, --asm and --doc
 * go along.
 */
class LintStep : public MaestroBase {
 public:
  /** The build at build_dir of the project at root (the current folder). */
  LintStep(Runner& runner, std::filesystem::path root, std::string build_dir,
           std::filesystem::path termux_home);
  /** False when something was found, or it couldn't run. */
  bool run(const LintRequest& request, std::ostream& out);
  /**
   * pyright in strict mode on the project's Python, when it is on the PATH
   * and the project has a pyrightconfig.json; false on a finding.
   */
  static bool pyright(Runner& runner, const std::filesystem::path& root,
                      std::ostream& out);

 private:
  Runner& runner_;
  std::filesystem::path root_;
  std::string build_dir_;
  std::filesystem::path termux_home_;
};

}  // namespace maestro

#endif  // MAESTRO_LINTSTEP_H
