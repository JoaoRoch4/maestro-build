// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_CODEINDEXSTEP_H
#define MAESTRO_CODEINDEXSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"
#include "target.h"

namespace maestro {

/**
 * The project's code index brought up to date after a good build (the
 * user, 2026-12-05: "nos dois", with OwlView's docmcp, which also does it
 * between builds when that is cheap). It runs the project's own
 * `codeindex index`, which reads the build whose compile database is the
 * newest (the one just made), so the docmcp server answers from a current
 * index.
 *
 * It never makes the first index (that one is by hand, as the docmcp's
 * rule says), never fails the build, and stays out of cloud and Termux:X11
 * builds: only an APK built here has the folder the index reads.
 */
class CodeIndexStep : public MaestroBase {
 public:
  /** The binary on the phone, from the project's root. */
  static constexpr std::string_view kPhoneBinary =
      "codeindex/build-termux/codeindex";
  /** The binary on a PC, from the project's root. */
  static constexpr std::string_view kPcBinary = "codeindex/build/codeindex";
  /** The database docmcp reads, from the project's root. */
  static constexpr std::string_view kDatabase = ".cache/codeindex/index.db";

  /** For the project at project, run by runner, on a PC or not. */
  CodeIndexStep(Runner& runner, std::filesystem::path project, bool on_pc);

  /** Why it won't run after target's build, or nullopt when it will. */
  [[nodiscard]] std::optional<std::string> skip_reason(
      const Target& target) const;

  /**
   * Runs `codeindex index` after target's build when skip_reason() allows:
   * the line that says what it did, or why it didn't.
   */
  std::string run(const Target& target);

  /**
   * The line for codeindex's output and exit code: its report (the last
   * line that is a JSON object) read for how many units it read again,
   * in how long, and its errors.
   */
  static std::string summary(const Captured& done);

 private:
  std::filesystem::path binary() const;

  Runner& runner_;
  std::filesystem::path project_;
  bool on_pc_;
};

}  // namespace maestro

#endif  // MAESTRO_CODEINDEXSTEP_H
