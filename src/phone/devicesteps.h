// SPDX-License-Identifier: BSD-3-Clause

// The phone's small steps around a build: the battery's temperature before
// it, and a Termux build opened on Termux:X11 (battery.py and x11.py, in
// C++). The background apps closed (-M) are freememory.h's.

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
