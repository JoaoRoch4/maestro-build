// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_REPORTER_H
#define MAESTRO_REPORTER_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * A part of maestro that answers the user or another program: its
 * refusals as `maestro: error:` lines, with argparse's exit codes, which
 * buildmcp and the tests read.
 */
class Reporter : public MaestroBase {
 protected:
  /** argparse's exit code for arguments it refuses. */
  static constexpr int kRefused = 2;
  /** Ctrl+C, as a shell reports it: 128 plus SIGINT. */
  static constexpr int kInterrupted = 130;

  /** Prints message as maestro's error; code, to be returned. */
  static int fail(std::string_view message, int code = kRefused);
};

}  // namespace maestro

#endif  // MAESTRO_REPORTER_H
