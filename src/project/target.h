// SPDX-License-Identifier: BSD-3-Clause

// The CMake presets a run builds and the APK it makes: buildapk/targets.py and
// buildapk/variant.py.

#ifndef MAESTRO_TARGET_H
#define MAESTRO_TARGET_H

#include <PCH.h>

#include "options.h"
#include "packages.h"

namespace maestro {

/**
 * The folder every build dir lives in, the cloud's too (targets.py's
 * BUILD_ROOT, since 2026-12-03: the user, "crie uma pasta build onde todos
 * os build-* ficam e muda o build comum para build-no-op").
 */
inline constexpr std::string_view kBuildRoot = "build";
/** The everyday presets' build dir (android, pc-android), in kBuildRoot. */
inline constexpr std::string_view kEverydayDir = "build-no-op";

/**
 * The release APK (the user's app) or the debuggable one beside it (-D, -X),
 * each with its package, its key and its file. The packages are the
 * project's (read_packages()): the debuggable APK adds a suffix to the app's
 * id, never to its classes' package (py/steps/variant.py).
 */
struct Variant {
  bool debuggable = false;
  /**
   * The debuggable APK's package suffix (CMakeLists.txt hands it to
   * android/build.gradle.kts): .debug for -D, .reldebug for -X.
   */
  std::string suffix = ".debug";

  /** The project's app id, with the suffix when debuggable. */
  std::string package(const Packages& packages) const;
  /**
   * For am start -n: the package, then the class's full name (the class
   * keeps the project's classes' package in every APK).
   */
  std::string activity(const Packages& packages) const;
  /**
   * The APK's file at stage (aligned, signed): MediaPlayerApp-<stage>.apk,
   * or MediaPlayerApp-<suffix without the dot>-<stage>.apk when debuggable.
   */
  std::string apk_name(std::string_view stage) const;
  /** zipalign's output, the APK apksigner signs (SignStep). */
  std::string aligned_name() const;
  std::string signed_name() const;
  /** home: the one holding ~/.android (Termux's on the phone). */
  std::string keystore(std::string_view home) const;
  std::string key_alias() const;
  /**
   * apksigner's --ks-pass: the debug key's well-known password, the release
   * key's from its file (never on a command line).
   */
  std::string keystore_pass(std::string_view home) const;
};

/** A configure preset of CMakePresets.json and its build directory. */
struct Target {
  std::string preset;
  std::string build_dir;
  std::string parts; /**< What its build step builds, for the step's name. */
  bool debuggable = false;
  /** Its package's suffix, when debuggable. */
  std::string suffix = ".debug";
  /**
   * Built by GitHub Actions: the workflow's input variant (release, debug,
   * relDbg, max); empty for a build here.
   */
  std::string cloud = {};

  Variant variant() const { return Variant{debuggable, suffix}; }
  /** For Termux:X11 (a termux preset; built here only since 2026-12-06). */
  bool is_termux() const { return preset.starts_with("termux"); }
  std::string cache() const { return build_dir + "/CMakeCache.txt"; }
  std::string vcpkg_installed() const { return build_dir + "/vcpkg_installed"; }
  std::string vcpkg_stamp() const {
    return vcpkg_installed() + "/.buildApk-installed";
  }
  /** What Gradle made: assembleRelease's unsigned APK, or assembleDebug's. */
  std::string unsigned_apk() const;
  /** unsigned_apk() after zipalign, before apksigner. */
  std::string aligned_apk() const;
  std::string signed_apk() const;
  /** The APK's builds (androiddeployqt and Gradle), not Termux's. */
  bool uses_gradle() const;
  /**
   * An APK to sign and install: one built here (uses_gradle()) or one the
   * cloud's build-apk.yml built (android-ci-max…), whose parts are "GitHub
   * Actions" and not Gradle; not Termux's, here or in the cloud.
   */
  bool makes_apk() const { return !is_termux(); }

  bool operator==(const Target&) const = default;
};

/**
 * cli.py's CommandLine.target(): the preset the options name (on the PC, an
 * APK's pc-* one). Run after check().
 */
Target target_for(const Options& options, bool on_pc);

/**
 * cli.py's CommandLine.targets(): the presets the options name, one, or
 * with --all every version (the app's and both debuggable APKs', or with
 * --termux Termux's four), in that order; two or more of -x, -D and -X
 * queue one build each, in --all's order (2026-12-06).
 */
std::vector<Target> targets_for(const Options& options, bool on_pc);

/**
 * Whether two or more of -x, -D and -X are on: a queue of builds, which,
 * as --all, opens none (the user, 2026-12-06: "em build em fila nao abre").
 */
bool is_queue(const Options& options);

/**
 * The target a build here makes with preset (android, pc-android-max,
 * termux-debug…): what `maestro step` gets from the run's worker. A cloud one
 * (android-ci-max…) only with cloud: it builds nothing here, but its APK
 * is signed here.
 */
std::optional<Target> target_named(std::string_view preset, bool cloud = false);

/**
 * A cloud target by its preset and its workflow's input variant (release,
 * debug, relDbg): build-apk.yml's APKs.
 */
std::optional<Target> cloud_target(std::string_view preset,
                                   std::string_view cloud);

}  // namespace maestro

#endif  // MAESTRO_TARGET_H
