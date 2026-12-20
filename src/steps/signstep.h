// SPDX-License-Identifier: BSD-3-Clause

// Aligning a target's APK and signing it with its variant's key: signing.py,
// in C++, with zipalign.

#ifndef MAESTRO_SIGNSTEP_H
#define MAESTRO_SIGNSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"
#include "target.h"

namespace maestro {

/**
 * The alignment every APK gets before it is signed (the user, 2026-12-20:
 * "faz o maestro alinhar o apk pra 16 4"), zipalign's -P and <align>: an
 * uncompressed native library at a 16 KB page boundary, so a phone with
 * 16 KB pages (Android 15 on) can map it from the APK where it lies, and
 * every other uncompressed entry at 4 bytes. A compressed library is
 * unpacked at install and needs none.
 */
inline constexpr int kLibPageKb = 16;
inline constexpr int kEntryAlignBytes = 4;

/**
 * Aligns a target's APK (zipalign, kLibPageKb and kEntryAlignBytes), then
 * signs it with its variant's key: the release key (Termux's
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
   * zipalign's command: the unsigned APK aligned into the target's
   * aligned_apk(), which it overwrites (-f).
   */
  std::vector<std::string> align_command() const;
  /**
   * apksigner's command: it signs the aligned APK and keeps zipalign's
   * alignment (--alignment-preserved). On the PC through env, on the phone
   * with Termux's PATH (its apksigner), paths relative to the project.
   */
  std::vector<std::string> command() const;
  /** zipalign -c: the signed APK's alignment, checked (exit 1 if wrong). */
  std::vector<std::string> check_command() const;
  /**
   * The step `sign` (`sign (debug key)` for a debuggable APK): align, sign,
   * check, then the signed APK and its size. False when a key file is
   * missing or one of the three failed (the aligned APK is kept then).
   */
  bool run(std::ostream& out);

 private:
  /** One program the step runs: its name in a failure, and its command. */
  struct Tool {
    std::string_view name;
    std::vector<std::string> (SignStep::*argv)() const;
  };
  /**
   * zipalign, apksigner, zipalign -c, in that order: the signature covers
   * the bytes, so the alignment comes before it and is only checked after.
   */
  static std::span<const Tool> tools();
  /**
   * tool's command on this host: on the PC through env, on the phone with
   * Termux's PATH and, from the container, through `native`.
   */
  std::vector<std::string> on_host(std::vector<std::string> tool) const;

  Runner& runner_;
  std::filesystem::path root_;
  Target target_;
  std::string home_;
  bool on_pc_;
  bool through_native_;
};

}  // namespace maestro

#endif  // MAESTRO_SIGNSTEP_H
