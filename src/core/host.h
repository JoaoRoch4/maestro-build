// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_HOST_H
#define MAESTRO_HOST_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"

namespace maestro {

/**
 * Where maestro runs: the phone (Termux, natively or from its Fedora
 * container, which sees Termux's folders too) or a PC, and the user's
 * folders. Read once, as maestro starts.
 */
class Host : public MaestroBase {
 public:
  /** Termux's prefix, seen from its container too. */
  static constexpr std::string_view kTermuxPrefix =
      "/data/data/com.termux/files/usr";

  /** The phone's Download folder, which every app sees. */
  static constexpr std::string_view kSharedDownloads =
      "/storage/emulated/0/Download";

  /** Termux's home, where its ~/vcpkg and ~/.gradle are. */
  static constexpr std::string_view kTermuxHome =
      "/data/data/com.termux/files/home";

  Host();

  /**
   * Whether this is a PC (common.py's on_pc()): no Termux here and no
   * `native` on the PATH to reach it.
   */
  bool on_pc() const { return on_pc_; }
  /** Whether Termux is here, natively or around the container. */
  bool termux() const { return termux_; }
  /** $HOME, or empty. */
  [[nodiscard]] const std::string& home() const MAESTRO_LIFETIMEBOUND {
    return home_;
  }
  /**
   * Where a file goes to be picked by another app: the phone's Download
   * folder (its shared storage, seen from the container too), or
   * ~/Downloads on a PC.
   */
  [[nodiscard]] std::filesystem::path downloads() const;
  /**
   * maestro's own file outside any project (project.h's config_file()):
   * the project it builds and the last build.
   */
  std::filesystem::path config_path() const;

  /**
   * What Termux's own shell sets and a maestro started elsewhere on the
   * phone lacks, each as NAME and value: PREFIX, in the Fedora container's
   * shell, where `maestro` runs without `native` (the user, 2026-12-20:
   * "faz a correção no maestro"). Termux's CMake (4.5.2) reads
   * `$PREFIX/include/android/api-level.h` on an Android host without a
   * CMAKE_SYSTEM_VERSION, and with an empty PREFIX vcpkg stopped at the
   * arm64-termux triplet's compiler detection. Nothing on a PC (termux
   * false) or when PREFIX is already set (prefix: the current one).
   */
  [[nodiscard]] static std::vector<std::pair<std::string, std::string>>
  missing_environment(bool termux, std::string_view prefix);

 private:
  bool termux_;
  bool on_pc_;
  std::string home_;
};

}  // namespace maestro

#endif  // MAESTRO_HOST_H
