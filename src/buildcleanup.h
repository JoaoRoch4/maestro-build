// SPDX-License-Identifier: BSD-3-Clause

// The build's leftovers, removed once a run here ends well:
// buildapk/cleanup.py's BuildCleanup, in C++.

#ifndef MAESTRO_BUILDCLEANUP_H
#define MAESTRO_BUILDCLEANUP_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * What a build here leaves behind and no later build reads, removed at the
 * end of a run that succeeded (the user's request of 2026-12-04: "uma
 * etapa no buildapk que limpa o lixo de build depois terminar"):
 *
 * - everything in vcpkg's buildtrees/ and packages/, in the vcpkg of each
 *   preset's toolchain (Termux's ~/vcpkg; the PC's $VCPKG_ROOT). The
 *   folders stay, empty. Skipped while any vcpkg runs, since they are
 *   shared;
 * - the logs of Gradle's daemons no longer running: the build's part is in
 *   logs/java-<preset>-<date>.log already.
 *
 * Never a cache: not ccache, vcpkg's binary cache or its downloads/, the
 * build dirs, Gradle's caches/. Not after a failure either: buildtrees/
 * holds the logs of the port that failed.
 */
class BuildCleanup : public MaestroBase {
 public:
  /** vcpkg's folders of each port on its way into a vcpkg_installed. */
  static constexpr std::array<std::string_view, 2> kVcpkgLeftovers = {
      "buildtrees", "packages"};

  /**
   * For the vcpkgs at vcpkg_roots and the Gradle home gradle_home, reading
   * the processes from proc (/proc, or a tree of the tests').
   */
  BuildCleanup(std::vector<std::filesystem::path> vcpkg_roots,
               std::filesystem::path gradle_home,
               std::filesystem::path proc = "/proc");

  /** Removes them, saying on out what it freed: the bytes freed. */
  std::uintmax_t run(std::ostream& out) const;

  /** A vcpkg among the running processes. */
  bool vcpkg_running() const;
  /**
   * A daemon log (daemon-<pid>.out.log) whose daemon is no longer running;
   * false for any other file.
   */
  bool stopped(const std::filesystem::path& log) const;

  /** Bytes under path, links counted as themselves and never followed. */
  static std::uintmax_t size_of(const std::filesystem::path& path);

 private:
  /**
   * paths removed: how many and their bytes. One that resists is named on
   * out and left.
   */
  static std::pair<int, std::uintmax_t> empty(
      const std::vector<std::filesystem::path>& paths, std::ostream& out);

  std::vector<std::filesystem::path> vcpkg_roots_;
  std::filesystem::path gradle_home_;
  std::filesystem::path proc_;
};

}  // namespace maestro

#endif  // MAESTRO_BUILDCLEANUP_H
