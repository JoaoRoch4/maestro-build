// SPDX-License-Identifier: BSD-3-Clause

// vcpkg.json's libraries for a preset's triplet, when they changed:
// cmakebuild.py's vcpkg_install(), in C++. py/'s worker runs it between the
// clean and the configure, as `maestro vcpkg <preset>` (MAESTRO_BIN).

#ifndef MAESTRO_VCPKGSTEP_H
#define MAESTRO_VCPKGSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "presets.h"
#include "process.h"

namespace maestro {

/**
 * One preset's `vcpkg install`: the vcpkg of its toolchain, its triplets
 * (the project's overlays, Termux's ~/vcpkg-triplets, vcpkg's own), the
 * project's overlay ports, into <build dir>/vcpkg_installed. Skipped while
 * the stamp there is newer than every input (kInputs, and every file and
 * folder of kFolders: a list of named files missed a new port or patch
 * until 2026-11-14).
 */
class VcpkgStep : public MaestroBase {
 public:
  /** The files a vcpkg install depends on, in the project's root. */
  static constexpr std::array<std::string_view, 3> kInputs = {
      "vcpkg.json", "vcpkg-configuration.json", "CMakePresets.json"};
  /** The folders whose every file and folder it depends on too. */
  static constexpr std::array<std::string_view, 2> kFolders = {"ports",
                                                               "triplets"};
  /** In <build dir>/vcpkg_installed: when the last install ended well. */
  static constexpr std::string_view kStamp = ".buildApk-installed";
  /** Termux's PATH for the commands it runs (common.py's TERMUX_PATH). */
  static constexpr std::string_view kTermuxPath =
      "PATH=/data/data/com.termux/files/usr/bin:/system/bin";

  /** What an install needs, read from the preset. */
  struct Plan {
    std::filesystem::path vcpkg; /**< The vcpkg executable. */
    std::filesystem::path root;  /**< Its root (--vcpkg-root). */
    std::string triplet;         /**< VCPKG_TARGET_TRIPLET. */
    std::string host_triplet;    /**< VCPKG_HOST_TRIPLET. */
    std::vector<std::filesystem::path> overlay_triplets;
    std::vector<std::filesystem::path> overlay_ports;
    std::map<std::string, std::string> environment; /**< The preset's. */
    std::filesystem::path installed; /**< <build dir>/vcpkg_installed. */

    bool operator==(const Plan&) const = default;
  };

  /**
   * For the project at root, read from presets, run by runner. on_phone:
   * the command gets Termux's PATH; through_native: it goes through
   * `native` (maestro in the container, not in Termux itself).
   */
  VcpkgStep(Runner& runner, std::filesystem::path root, const Presets& presets,
            bool on_phone, bool through_native);

  /**
   * preset's plan, or why there is none: a toolchain that isn't vcpkg's, a
   * vcpkg or a triplet that isn't there, no triplet or build dir.
   */
  std::expected<Plan, std::string> plan(const std::string& preset,
                                        const Presets::Env& env) const;

  /** What an install is current with, in the project's root, sorted. */
  std::vector<std::filesystem::path> inputs() const;
  /** Whether plan's install is newer than every input. */
  bool current(const Plan& plan) const;

  /** The command that installs plan with jobs at once. */
  std::vector<std::string> command(const Plan& plan, int jobs) const;

  /**
   * Installs preset's libraries when needed, printing its step on out:
   * 0, or the step's failure as an exit code (1) with its reason on out.
   * Without a vcpkg.json there is nothing to install.
   */
  int run(const std::string& preset, const Presets::Env& env, int jobs,
          std::ostream& out);

 private:
  Runner& runner_;
  std::filesystem::path root_;
  const Presets& presets_;
  bool on_phone_;
  bool through_native_;
};

}  // namespace maestro

#endif  // MAESTRO_VCPKGSTEP_H
