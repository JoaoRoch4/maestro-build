// SPDX-License-Identifier: BSD-3-Clause

// ready-apk/: a copy of every APK maestro signs (buildapk/readyapk.py).

#ifndef MAESTRO_READYAPK_H
#define MAESTRO_READYAPK_H

#include <PCH.h>

#include "maestrobase.h"
#include "packages.h"
#include "target.h"

namespace maestro {

/**
 * A signed APK kept in ready-apk/ as <package>-<version>.apk, beside the
 * others: the app, …debug and …reldebug, each version once (a build of the
 * same version replaces its file). The user's request of 2026-12-03:
 * "cria um pasta ready-apk para os apks assinados" (gitignored in the
 * project).
 */
class ReadyApk : public MaestroBase {
 public:
  /** The folder, in the project's root. */
  static constexpr std::string_view kReady = "ready-apk";
  /**
   * The commit's version (cmake/appversion.cmake reads it into the APK's
   * versionName); a cloud build's is its commit's, which the cloud step
   * writes beside the downloaded APK.
   */
  static constexpr std::string_view kVersionFile = "VERSION";

  /** target's APK, in the project at root, named with packages. */
  ReadyApk(Target target, std::filesystem::path root, Packages packages);

  /**
   * The APK's version: the one a cloud build recorded in its build dir,
   * else the checkout's VERSION, else "unknown".
   */
  std::string version() const;
  /** Where its copy goes: ready-apk/<package>-<version>.apk. */
  std::filesystem::path path() const;
  /** Copies the signed APK there: the copy's path, or why it couldn't. */
  [[nodiscard]] std::expected<std::filesystem::path, std::string> keep() const;

 private:
  Target target_;
  std::filesystem::path root_;
  Packages packages_;
};

}  // namespace maestro

#endif  // MAESTRO_READYAPK_H
