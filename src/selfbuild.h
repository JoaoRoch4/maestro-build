// SPDX-License-Identifier: BSD-3-Clause

// `maestro self`: maestro rebuilt from its own sources, logged, and the new
// binary opened in this one's place (the user, 2026-12-05: "faz o maestro
// se recompilar o proprio codigo com log e fechar abrir o novo exe", "com
// maestro self").

#ifndef MAESTRO_SELFBUILD_H
#define MAESTRO_SELFBUILD_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/**
 * maestro's own build, CLAUDE.md's chain: configured when the build folder
 * has no cache yet, built at kJobs, tested and installed, each step only
 * after the one before it passed (an install after a failed build would
 * copy the old binary). Every line goes to the terminal and to the log,
 * which ends with `== exit <code>`, as maestromcp's selfbuild.py reads it.
 */
class SelfBuild : public MaestroBase {
 public:
  /** The termux preset's build folder, in the sources. */
  static constexpr std::string_view kBuildDir = "build-termux";
  /** CLAUDE.md: -j 3 on the phone (lmkd kills Termux when memory ends). */
  static constexpr int kJobs = 3;

  /**
   * source: maestro's sources (maestro_source()); self: the running binary
   * (self_path(), read before the install replaces it).
   */
  SelfBuild(Runner& runner, PhoneAccess access, std::filesystem::path source,
            std::filesystem::path self, std::ostream& out);

  /** `logs/self-<date>.log` in the sources, for a build started at now. */
  [[nodiscard]] std::filesystem::path log_path(std::time_t now) const;
  /**
   * The chain, logged in log: 0 when every step passed, else the first
   * failing step's code. A running binary can't be written over (Linux's
   * "Text file busy") but can be renamed: outside the build folder, self
   * is moved to `<self>.old` before the install and removed after it, or
   * put back when the install fails or writes elsewhere.
   */
  [[nodiscard]] int run(const std::filesystem::path& log);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::filesystem::path source_;
  std::filesystem::path self_;
  std::ostream& out_;
};

}  // namespace maestro

#endif  // MAESTRO_SELFBUILD_H
