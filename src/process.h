// SPDX-License-Identifier: BSD-3-Clause

// Running a program in the foreground, as a shell does (common.py's
// stream() without the capture, for now).

#ifndef MAESTRO_PROCESS_H
#define MAESTRO_PROCESS_H

#include <expected>
#include <span>
#include <string>

namespace maestro {

/**
 * Runs argv (its first found on the PATH, as exec finds it) on this terminal
 * and waits for it.
 * The result is its exit code, or 128 plus the signal that ended it. Ctrl+C
 * goes to it alone while it runs, as a shell leaves it (buildApk.py's
 * front stops its run on the first one, and leaves it going on the second);
 * the error is why it couldn't start.
 */
std::expected<int, std::string> run_foreground(
    std::span<const std::string> argv);

}  // namespace maestro

#endif  // MAESTRO_PROCESS_H
