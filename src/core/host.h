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
   * maestro's own file outside any project (project.h's config_file()):
   * the project it builds and the last build.
   */
  std::filesystem::path config_path() const;

 private:
  bool termux_;
  bool on_pc_;
  std::string home_;
};

}  // namespace maestro

#endif  // MAESTRO_HOST_H
