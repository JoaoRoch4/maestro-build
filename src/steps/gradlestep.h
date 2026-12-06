// SPDX-License-Identifier: BSD-3-Clause

// The APK's Java side for one build dir: what it builds with, Gradle's
// daemons, the Maven libraries it resolved (gradle.py, in C++).

#ifndef MAESTRO_GRADLESTEP_H
#define MAESTRO_GRADLESTEP_H

#include <PCH.h>

#include "apkoutput.h"
#include "maestrobase.h"
#include "process.h"

namespace maestro {

/**
 * Gradle for one build dir's APK: the step `java` (the JDK, Gradle, the
 * Maven repositories and libraries, Gradle's settings as they apply), the
 * step `gradle and java` after a build (what Gradle did and what its
 * daemon logged meanwhile), the daemon's last lines after a failure, the
 * Maven tree with --verbose, and `gradlew --stop` before the checks.
 */
class GradleStep : public MaestroBase {
 public:
  /** The Gradle file the build reads (Kotlin since OwlView 0.0.1). */
  static constexpr std::string_view kGradleFile = "android/build.gradle.kts";
  /** Gradle's settings worth seeing: ~/.gradle's win over the project's. */
  static constexpr std::array<std::string_view, 8> kGradleKeys = {
      "org.gradle.jvmargs",
      "org.gradle.workers.max",
      "org.gradle.parallel",
      "org.gradle.caching",
      "org.gradle.configuration-cache",
      "org.gradle.daemon.idletimeout",
      "kotlin.compiler.execution.strategy",
      "android.aapt2FromMavenOverride"};

  /**
   * For the project at root, its build dir build_dir (relative to root),
   * Gradle's home gradle_home (~/.gradle), run by runner.
   */
  GradleStep(Runner& runner, std::filesystem::path root,
             std::filesystem::path build_dir,
             std::filesystem::path gradle_home);

  /** A .properties file's key=value lines; empty when there is none. */
  static std::map<std::string, std::string> properties(
      const std::filesystem::path& path);

  /** The step java on out; verbose adds GRADLE_OPTS. */
  void report(std::ostream& out, bool verbose) const;

  /**
   * The step `gradle and java` after a build of the APK (the user's request
   * of 2026-11-20): what Gradle did, from the build's lines, and what its
   * daemon's JVM logged since (its log in ~/.gradle/daemon; on out without
   * the DEBUG lines, whole in output's java log), then where the two logs
   * are. shown: the most daemon lines on out.
   */
  void summary(std::ostream& out, const std::vector<std::string>& lines,
               std::chrono::system_clock::time_point since,
               const ApkOutput* output, int shown = 30) const;

  /** The end of the newest daemon log: the JVM's own errors land there. */
  void daemon_tail(std::ostream& out, int lines = 40) const;

  /**
   * --verbose: the resolved Maven libraries into logs/, the direct shown;
   * whether gradlew dependencies went well.
   */
  bool maven_tree(std::ostream& out, std::string_view preset) const;

  /** Gradle's daemons stopped (gradlew --stop), before the C++ checks. */
  void stop(std::ostream& out) const;

  /**
   * A daemon log line's time ("2026-12-05T12:00:00.123-0400"), or nullopt
   * when it isn't one.
   */
  static std::optional<std::chrono::system_clock::time_point> daemon_time(
      std::string_view text);

 private:
  /** The newest daemon-*.out.log under ~/.gradle/daemon, or nullopt. */
  std::optional<std::filesystem::path> newest_daemon_log() const;
  /** The command that runs gradlew with args in android-build/. */
  std::vector<std::string> gradlew(
      std::initializer_list<std::string> args) const;

  Runner& runner_;
  std::filesystem::path root_;
  std::filesystem::path android_build_; /**< root/<build dir>/android-build */
  std::filesystem::path gradle_home_;
};

}  // namespace maestro

#endif  // MAESTRO_GRADLESTEP_H
