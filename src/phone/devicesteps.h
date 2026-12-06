// SPDX-License-Identifier: BSD-3-Clause

// The phone's small steps around a build: the battery's temperature before
// it, the background apps closed (-M), and a Termux build opened on
// Termux:X11 (battery.py, freememory.py and x11.py, in C++).

#ifndef MAESTRO_DEVICESTEPS_H
#define MAESTRO_DEVICESTEPS_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/** The battery's temperature (termux-battery-status). */
class Battery : public MaestroBase {
 public:
  /**
   * Above this no build starts: the user's choice on 2026-10-16 (it was
   * 42), so in practice ColorOS's own thermal limits rule.
   */
  static constexpr double kHotCelsius = 90.0;

  Battery(Runner& runner, PhoneAccess access, std::ostream& out);
  /** Its temperature, or nullopt when Termux:API doesn't say. */
  std::optional<double> celsius();
  /** False when the phone is hot, unless forced. */
  bool check(bool force);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
};

/**
 * --free-memory (-M, 2026-11-16): FreeMemory.py (an installed tool,
 * Termux's ~/.local/bin) closes the background apps before the build. With
 * -w the browsers, YouTube and YouTube Music are spared too.
 */
class FreeMemory : public MaestroBase {
 public:
  FreeMemory(Runner& runner, PhoneAccess access, std::ostream& out);
  /** FreeMemory.py's arguments: one --keep per app -w spares. */
  static std::vector<std::string> command(bool browsers_on);
  /** The step `free memory`; false when the tool failed. */
  bool run(bool browsers_on);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
};

/**
 * The project's own scripts that open a Termux build: run-termux.sh (the
 * app) and qml-preview.sh (the preview build).
 */
class TermuxX11 : public MaestroBase {
 public:
  TermuxX11(Runner& runner, PhoneAccess access, std::ostream& out);
  /** The script's command, for the build that went to build_dir. */
  std::vector<std::string> command(const std::string& build_dir,
                                   bool preview) const;
  /** The step `open on Termux:X11`; false when the script failed. */
  bool open(const std::string& build_dir, bool preview);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
};

}  // namespace maestro

#endif  // MAESTRO_DEVICESTEPS_H
