// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_KOTLINDAEMONS_H
#define MAESTRO_KOTLINDAEMONS_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * Kotlin's compile daemons, open only while a build uses them (the user,
 * 2026-12-01: "o daemon do kotlin só pode estar aberto quando estiver sendo
 * usado. se não estiver desliga").
 *
 * The daemon, a JVM of its own, outlives the Gradle build that started it
 * until its idle timeout (gradlew --stop leaves it), holding its heap, and
 * Android's lmkd takes Termux and the container down when memory runs out. A
 * build is a Gradle client running (gradlew's GradleWrapperMain, or gradle's
 * GradleMain): while one is, every daemon stays, since another session may
 * be building. It reads the processes from proc (/proc, or a tree of the
 * tests') and signals through a kill of the caller's, so the tests never
 * touch a real process.
 */
class KotlinDaemons : public MaestroBase {
 public:
  /** How a process gets a signal: ::kill, or a stand-in of the tests. */
  using Kill = std::function<int(pid_t, int)>;

  /** The daemon's main class, a whole argument of its command line. */
  static constexpr std::string_view kDaemon =
      "org.jetbrains.kotlin.daemon.KotlinCompileDaemon";
  /** A Gradle build's client: gradlew's main class, and gradle's. */
  static constexpr std::array<std::string_view, 2> kGradleClients = {
      "org.gradle.wrapper.GradleWrapperMain", "org.gradle.launcher.GradleMain"};

  /** The processes of proc, maestro's own left out. */
  explicit KotlinDaemons(std::filesystem::path proc = "/proc");

  /** The compile daemons running, by pid. */
  std::vector<pid_t> daemons() const;

  /** Whether a Gradle build is running. */
  bool building() const;

  /**
   * SIGTERM to each daemon when no build is running: how many took it. None
   * while a build is.
   */
  int stop_idle(const Kill& kill) const;

 private:
  /** A process: its pid and its command line's arguments. */
  struct Process {
    pid_t pid = 0;
    std::vector<std::string> argv;
  };

  /** Every process proc shows, by pid, but this one. */
  std::vector<Process> processes() const;

  std::filesystem::path proc_; /**< /proc, or the tests' tree. */
};

}  // namespace maestro

#endif  // MAESTRO_KOTLINDAEMONS_H
