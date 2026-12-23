// SPDX-License-Identifier: BSD-3-Clause

// One target's build: its dir cleaned when it must be, vcpkg's libraries,
// CMake's configure, then the build (C++, QML, and for the APK
// androiddeployqt and Gradle), each only when needed: cmakebuild.py and
// worker.py's build(), in C++.

#ifndef MAESTRO_CMAKESTEP_H
#define MAESTRO_CMAKESTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "presets.h"
#include "process.h"
#include "target.h"

namespace maestro {

/** How a target's build runs: from the worker's --clean, --jobs, -v. */
struct BuildRequest {
  bool clean = false;      /**< --clean: the build dir starts over. */
  std::optional<int> jobs; /**< --jobs, else by the free memory. */
  bool verbose = false;    /**< --verbose: all of Gradle on screen. */

  bool operator==(const BuildRequest&) const = default;
};

/**
 * CMake for one target in the project at root: clean(), configure() and
 * build(), and all of a target's build steps in order (run()).
 */
class CMakeStep : public MaestroBase {
 public:
  /** What a clean build keeps of its build dir: the unity blocks. */
  static constexpr std::string_view kKeepOnClean = "unitybuild";

  /**
   * target's build in the project at root (its presets read in presets),
   * run by runner. through_native: commands go through `native` (maestro
   * in the container); on_pc and gradle_home as the Host has them.
   */
  CMakeStep(Runner& runner, std::filesystem::path root, const Presets& presets,
            Target target, bool on_pc, bool through_native,
            std::filesystem::path gradle_home);

  /**
   * Deletes the build dir's content (unitybuild/ kept) when asked, or when
   * its toolchain isn't the preset's (CMake keeps the old one on an existing
   * cache), or when its compiler says another version than the configure
   * wrote down (ninja doesn't see it, and the new clang refuses the old
   * PCH). False when it couldn't.
   */
  bool clean(bool asked, std::ostream& out);
  /**
   * cmake --preset, when no configure has finished yet (a cache and a
   * build.ninja) or CMakePresets.json changed since the last good one: its
   * date is on a stamp in the build dir. False when it failed.
   */
  bool configure(std::ostream& out);
  /**
   * C++ and QML, and for the APK androiddeployqt and Gradle; jobs at once.
   * Once more after ld.lld's random "Pointer tag" abort. The APK step's
   * output goes whole to its own file (ApkOutput); after a failure, its
   * end and the Gradle daemon's. False when it failed.
   */
  bool build(int jobs, bool verbose, std::ostream& out);

  /**
   * The APK's yt-dlp and gallery-dl zips alone (`maestro zips`; the user,
   * 2026-12-20: "Faz o maestro compilar o gallerydl e ytpdl com o make"):
   * the project's ytdlp_zipapp and gallerydl_zip targets, made by make
   * (cmake/ytdlp_zipapp.py, android/gallerydl/Makefile), after a configure
   * when the build dir has none.
   */
  [[nodiscard]] bool zips(std::ostream& out);

  /**
   * The whole of worker.py's build(): clean, vcpkg, configure, the java
   * report, the build, the Maven tree with verbose; 0, or 1 at the first
   * that fails.
   */
  int run(const BuildRequest& request, std::ostream& out);

  /** A variable's value in the build dir's CMake cache, if any. */
  [[nodiscard]] std::optional<std::string> cached(std::string_view name) const;

 private:
  std::vector<std::string> native(std::vector<std::string> argv) const;
  /**
   * Whether the build dir was configured with the vcpkg_installed/ of its own
   * that the preset no longer uses (VCPKG_INSTALLED_DIR). By the end of the
   * cached path, never by comparing the two: a path written another way must
   * not configure again on every build.
   */
  [[nodiscard]] bool libraries_moved() const;
  /**
   * After libraries_moved(): the CMake cache gone, whose *_DIR entries name
   * the old folder, so the next configure finds the libraries again.
   */
  void unconfigure(std::ostream& out) const;
  /** Why the build dir starts over for its toolchain, if it does. */
  [[nodiscard]] std::optional<std::string> toolchain_changed() const;
  /**
   * Why the build dir starts over for its compiler, if it does: the one
   * CMake wrote down answers `--version` with another clang. Nothing when
   * it doesn't answer, or not as clang: the dir stays on a doubt.
   */
  [[nodiscard]] std::optional<std::string> compiler_changed() const;

  Runner& runner_;
  std::filesystem::path root_;
  const Presets& presets_;
  Target target_;
  bool on_pc_;
  bool through_native_;
  std::filesystem::path gradle_home_;
};

}  // namespace maestro

#endif  // MAESTRO_CMAKESTEP_H
