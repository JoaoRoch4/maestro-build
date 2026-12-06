// SPDX-License-Identifier: BSD-3-Clause

// --cloud: GitHub Actions builds the APK, or the app for Termux:X11; its
// run followed and its log kept (cloud.py, in C++).

#ifndef MAESTRO_CLOUDSTEP_H
#define MAESTRO_CLOUDSTEP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"
#include "target.h"

namespace maestro {

/** A workflow run as `gh run list --json` gives it. */
struct CloudBuildRun {
  long databaseId = 0;
  std::string status;
  std::optional<std::string> conclusion;
  std::string displayTitle;

  bool operator==(const CloudBuildRun&) const = default;
};

/**
 * The APK of the commit on GitHub's main, built by GitHub Actions, its run
 * followed and its log kept; the phone signs it. With --all the debuggable
 * APKs too, each from a run of its own (the input variant). Every run is
 * found or started first, so they build at once, then each is watched to
 * its end and its artifact downloaded.
 */
class CloudStep : public MaestroBase {
 public:
  /** The project at root (the current folder), its logs in root/logs. */
  CloudStep(Runner& runner, std::filesystem::path root, std::ostream& out);

  /** The workflow that builds a cloud target. */
  static std::string workflow(const Target& target);
  /** The artifact's name its workflow uploads. */
  static std::string artifact(const Target& target);
  /**
   * Where the artifact's file lands: the APK where unsigned_apk() looks,
   * or the Termux executable's tarball in the build dir.
   */
  static std::string artifact_file(const Target& target);
  /**
   * The title a target's workflow gives its run: build-termux.yml's
   * always, build-apk.yml's for a debuggable variant; a release APK's run
   * keeps GitHub's own (nullopt).
   */
  [[nodiscard]] static std::optional<std::string> run_title(
      const Target& target);
  /** The steps' names: cloud, cloud (debug), cloud (termux, max). */
  static std::string label(const Target& target);
  /** The runs that build target's APK. */
  static std::vector<CloudBuildRun> runs_of(
      const Target& target, const std::vector<CloudBuildRun>& runs);
  /** gh workflow run's inputs for a new run of target. */
  static std::vector<std::string> dispatch_inputs(const Target& target);

  /** All of it for targets; false at the first failure, said why. */
  bool build(const std::vector<Target>& targets);

 private:
  std::string git_out(std::vector<std::string> args);
  [[nodiscard]] std::optional<std::string> commit();
  std::vector<CloudBuildRun> listed(const Target& target,
                                    const std::string& remote);
  [[nodiscard]] std::optional<std::string> run(const Target& target,
                                               const std::string& remote);
  bool finish(const Target& target, const std::string& run_id,
              const std::string& remote);
  int watch(const std::string& run_id);
  void log(const std::string& run_id, bool failed);
  bool failed(std::string_view why);

  Runner& runner_;
  std::filesystem::path root_;
  std::ostream& out_;
};

}  // namespace maestro

#endif  // MAESTRO_CLOUDSTEP_H
