"""The Java side of the APK's build: what is still Python of it. The steps
`java`, `gradle and java`, the Maven tree and gradlew --stop are maestro's
C++ since 2026-12-05 (src/gradlestep.cpp, src/apkoutput.cpp); here stay the
Gradle options the worker sets and Kotlin's compile daemons stopped at a
run's end."""

from __future__ import annotations

import os
import signal
from pathlib import Path

from .common import maestro_step
from .targets import Target


# Kotlin's compile daemon: a JVM of its own, which gradlew --stop leaves
# running until its idle timeout. Matched as a whole argument of its command
# line, never as text inside another (a shell's -c).
KOTLIN_DAEMON = b"org.jetbrains.kotlin.daemon.KotlinCompileDaemon"
# A Gradle build's client (gradlew's, gradle's): while one runs, Kotlin's
# daemons are in use (the user, 2026-12-01: "só pode estar aberto quando
# estiver sendo usado"). maestro's KotlinDaemons, in Python.
GRADLE_CLIENTS = (b"org.gradle.wrapper.GradleWrapperMain",
                  b"org.gradle.launcher.GradleMain")


# androiddeployqt runs gradlew with nothing but assembleRelease (--info only
# when it runs --verbose itself), so Gradle's settings go in through
# GRADLE_OPTS as -D properties, which need no reconfigure (2026-10-25).
# Every build: Gradle at info level, all of it in the APK step's own log
# (maestro's ApkOutput) and its gist on the screen (the user's request of 2026-11-20).
INFO_GRADLE = ("-Dorg.gradle.logging.level=info",)


# --verbose: Gradle at info (each Maven download is logged then), every
# deprecation, and whole stack traces.
VERBOSE_GRADLE = ("-Dorg.gradle.logging.level=info",
                  "-Dorg.gradle.warning.mode=all",
                  "-Dorg.gradle.logging.stacktrace=all")


class Gradle:
    """The APK's Java side for one target: its Gradle daemons, and Kotlin's
    compile daemons."""

    def __init__(self, target: Target) -> None:
        self.target = target

    def stop(self) -> None:
        """Gradle's daemons stopped before the C++ checks and at a run's
        end: maestro's `step gradle-stop` (src/gradlestep.cpp)."""
        maestro_step("gradle-stop", self.target.preset)

    @staticmethod
    def command_lines(proc: Path = Path("/proc")) -> dict[int, list[bytes]]:
        """Each process's arguments by pid, this one's left out (proc: /proc,
        or a stand-in for the tests)."""
        found: dict[int, list[bytes]] = {}
        for entry in proc.iterdir():
            if not entry.name.isdigit() or int(entry.name) == os.getpid():
                continue
            try:
                found[int(entry.name)] = (
                    (entry / "cmdline").read_bytes().split(b"\0"))
            except OSError:
                continue
        return found

    @staticmethod
    def kotlin_daemons(proc: Path = Path("/proc")) -> list[int]:
        """The pids of Kotlin's compile daemons running."""
        return sorted(pid for pid, argv in Gradle.command_lines(proc).items()
                      if KOTLIN_DAEMON in argv)

    @staticmethod
    def gradle_building(proc: Path = Path("/proc")) -> bool:
        """Whether a Gradle build is running here: one of another session's,
        whose Kotlin daemons stay."""
        return any(client in argv
                   for argv in Gradle.command_lines(proc).values()
                   for client in GRADLE_CLIENTS)

    @staticmethod
    def stop_kotlin(proc: Path = Path("/proc")) -> int:
        """Kotlin's compile daemons stopped (SIGTERM); how many. None while
        a Gradle build is running."""
        if Gradle.gradle_building(proc):
            return 0
        stopped = 0
        for pid in Gradle.kotlin_daemons(proc):
            try:
                os.kill(pid, signal.SIGTERM)
                stopped += 1
            except OSError:
                continue
        if stopped:
            print(f"kotlin: {stopped} compile daemon(s) stopped")
        return stopped
