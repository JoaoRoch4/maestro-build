// SPDX-License-Identifier: BSD-3-Clause

// Signing a target's APK with its variant's key: signing.py, in C++.

#ifndef MAESTRO_SIGNSTEP_H
#define MAESTRO_SIGNSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"
#include "target.h"

namespace maestro {

/**
 * Signs a target's APK with its variant's key: the release key (Termux's
 * ~/.android/release.keystore and release.pass, mode 600, in no
 * repository; without it the app can never be updated) or, for a
 * debuggable APK (a package of its own), Android's debug key. Never the
 * debug key for the app: its APK couldn't go over the installed one.
 */
class SignStep : public MaestroBase {
 public:
  /**
   * target's APK in the project at root, run by runner. home: the one
   * holding ~/.android (Termux's on the phone, the PC's own there);
   * through_native: apksigner goes through `native` (maestro in the
   * container).
   */
  SignStep(Runner& runner, std::filesystem::path root, Target target,
           std::string home, bool on_pc, bool through_native);

  /** The key's files that aren't there (a `pass:` password is none). */
  std::vector<std::string> missing() const;
  /**
   * apksigner's command: on the PC through env, on the phone with Termux's
   * PATH (its apksigner), paths relative to the project.
   */
  std::vector<std::string> command() const;
  /**
   * The step `sign` (`sign (debug key)` for a debuggable APK): the signed
   * APK and its size. False when a key file is missing or apksigner
   * failed.
   */
  bool run(std::ostream& out);

 private:
  Runner& runner_;
  std::filesystem::path root_;
  Target target_;
  std::string home_;
  bool on_pc_;
  bool through_native_;
};

}  // namespace maestro

#endif  // MAESTRO_SIGNSTEP_H
