// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_TESTRUN_H
#define MAESTRO_TESTRUN_H

#include <PCH.h>

#include "commands.h"
#include "process.h"
#include "reporter.h"
#include "ui.h"

namespace maestro {

/**
 * One cloud run, as `gh run list` and `gh run view` give it: its id, status
 * (queued, in_progress, completed...), conclusion (empty until it ends) and
 * page.
 */
struct CloudRun {
  std::string id;
  std::string status;
  std::string conclusion;
  std::string url;

  bool operator==(const CloudRun&) const = default;
};

/**
 * `maestro test` (and -T after a build): the project's tests, run from its
 * root (the cwd). In the cloud by default (OwlView's rule: the tests run
 * there, not on the phone, which is slow and heats up): GitHub's Tests run
 * (tests.yml) of the branch's commit on GitHub, one going or done well,
 * else a new one, followed to its end with the spinner on the Ui's
 * animation thread. Here with -l: tests/'s termux presets, configured,
 * built and run by ctest (-R only the tests its regex names), only on
 * Termux, the presets' one home. Everything through the Runner, which the
 * tests fake.
 */
class TestRun : public Reporter {
 public:
  /** The workflow of the project's tests. */
  static constexpr std::string_view kWorkflow = "tests.yml";
  /** The project's own CMake project of tests, and its preset. */
  static constexpr std::string_view kTestsDir = "tests";
  static constexpr std::string_view kPreset = "termux";
  /** Seconds between two looks at a cloud run. */
  static constexpr int kPollSeconds = 15;
  /** Looks for a run just started before giving up (3 s apart). */
  static constexpr int kDispatchLooks = 30;

  /**
   * termux: whether this is Termux, where tests/'s presets work; root: the
   * project's (the cwd, which the commands run in).
   */
  TestRun(Runner& runner, Ui& ui, bool termux,
          std::filesystem::path root = ".");

  /** The tests command asks for: 0 when they pass. */
  int run(const RunTests& command);

  /**
   * `gh run ... --jq` lines as CloudRuns: id, status, conclusion and url,
   * tab-separated, a run per line; a line without them is skipped.
   */
  static std::vector<CloudRun> parse_runs(std::string_view out);

 private:
  int cloud();
  int local(const std::optional<std::string>& only);

  // git's output, trimmed; empty when it fails.
  std::string git(const std::vector<std::string>& args);
  // The Tests runs of commit, newest first.
  [[nodiscard]] std::expected<std::vector<CloudRun>, std::string> runs_of(
      const std::string& commit);
  // A program on the terminal (handed over to it): its exit code.
  [[nodiscard]] std::expected<int, std::string> on_terminal(
      const std::vector<std::string>& argv);

  Runner& runner_;
  Ui& ui_;
  bool termux_;
  std::filesystem::path root_;
};

}  // namespace maestro

#endif  // MAESTRO_TESTRUN_H
