// SPDX-License-Identifier: BSD-3-Clause

// Running programs: on this terminal (as a shell does), or with their output
// captured (common.py's stream() and capture()). Everything that runs git,
// gh, cmake or py/'s steps go through a Runner, which the tests fake.

#ifndef MAESTRO_PROCESS_H
#define MAESTRO_PROCESS_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/** A finished program: its exit code and its output (stdout and stderr). */
struct Captured {
  int code = 0;
  std::string out;

  bool ok() const { return code == 0; }
  bool operator==(const Captured&) const = default;
};

/**
 * Runs argv (its first found on the PATH, as exec finds it) on this terminal
 * and waits for it. The result is its exit code, or 128 plus the signal that
 * ended it. Ctrl+C goes to it alone while it runs, as a shell leaves it
 * (the steps' front stops its run on the first one, and leaves it going
 * on the second); the error is why it couldn't start.
 */
std::expected<int, std::string> run_foreground(
    std::span<const std::string> argv);

/**
 * Runs argv with its stdin on /dev/null and its stdout and stderr read
 * together, as run_foreground() finds and waits for it; the error is why it
 * couldn't start. The output is UTF-8, its bad bytes replaced.
 */
std::expected<Captured, std::string> run_captured(
    std::span<const std::string> argv);

/**
 * Runs argv with its stdout read a line at a time as it comes, each given to
 * on_line with its newline (the last one without, if it has none); its
 * stdin and stderr stay this terminal's. Found, waited for and Ctrl+C left
 * to it as run_foreground() does: `maestro tail` paints `tail -F`'s lines.
 * with_stderr: its stderr read in the same lines (common.py's stream()).
 * The error is why it couldn't start.
 */
std::expected<int, std::string> run_lines(
    std::span<const std::string> argv,
    const std::function<void(std::string_view)>& on_line,
    bool with_stderr = false);

/** How maestro runs programs, in the current folder. */
class Runner : public MaestroBase {
 public:
  Runner() = default;
  Runner(const Runner&) = delete;
  Runner& operator=(const Runner&) = delete;
  virtual ~Runner() = default;
  /** On the terminal: its exit code (run_foreground()). */
  virtual std::expected<int, std::string> run(
      const std::vector<std::string>& argv) = 0;
  /** Its output captured (run_captured()). */
  virtual std::expected<Captured, std::string> capture(
      const std::vector<std::string>& argv) = 0;
  /**
   * Its output (stdout and stderr together) a line at a time to on_line as
   * it comes (run_lines()): a build's lines, filtered as they come.
   */
  virtual std::expected<int, std::string> stream(
      const std::vector<std::string>& argv,
      const std::function<void(std::string_view)>& on_line) {
    return run_lines(argv, on_line, /*with_stderr=*/true);
  }
  /** Waits that long before polling again (a cloud run's state). */
  virtual void sleep(int seconds) = 0;
};

/** The real one. */
class SystemRunner : public Runner {
 public:
  std::expected<int, std::string> run(
      const std::vector<std::string>& argv) override;
  std::expected<Captured, std::string> capture(
      const std::vector<std::string>& argv) override;
  void sleep(int seconds) override;
};

}  // namespace maestro

#endif  // MAESTRO_PROCESS_H
