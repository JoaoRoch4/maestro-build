"""The Java side of the APK's build: the JDK, Gradle, Maven (java.py until
2026-10-25)."""

from __future__ import annotations

import os
import re
import signal
import subprocess
from datetime import datetime
from pathlib import Path

from .apkoutput import ApkOutput
from .common import Failure, capture, step, stream, user_home
from .runlog import LOGS
from .targets import Target


# The Java side of the APK's build (2026-10-25, the user's request: more logs,
# Gradle and Maven above all). androiddeployqt runs gradlew with nothing but
# assembleRelease (--info only when it runs --verbose itself), so Gradle's
# settings go in through GRADLE_OPTS as -D properties, which need no
# reconfigure.
GRADLE_HOME = Path(user_home(), ".gradle")


# A Maven coordinate in android/build.gradle.kts: classpath, implementation,
# api, platform(...). Kotlin names a configuration by string when the plugin
# comes from buildscript ("implementation"("g:a:v")); Groovy's bare form
# (implementation 'g:a:v', until 0.0.1) still matches.
MAVEN_LINE = re.compile(r"""^\s*["']?(classpath|implementation|api)["']?"""
                        r"""\s*\(?\s*(?:platform\()?['"]([^'"\s]+:[^'"\s]+)['"]""",
                        re.M)


# The Gradle file the build reads (Kotlin since OwlView 0.0.1).
GRADLE_FILE = Path("android/build.gradle.kts")


REPOSITORY = re.compile(r"^\s*(google\(\)|mavenCentral\(\)|maven\s*\{[^}]*\})",
                        re.M)


# Gradle's settings worth seeing, as they apply: ~/.gradle/gradle.properties
# wins over the project's (androiddeployqt's copy of Qt's template).
GRADLE_KEYS = ("org.gradle.jvmargs", "org.gradle.workers.max",
               "org.gradle.parallel", "org.gradle.caching",
               "org.gradle.configuration-cache", "org.gradle.daemon.idletimeout",
               "kotlin.compiler.execution.strategy",
               "android.aapt2FromMavenOverride")


# Kotlin's compile daemon: a JVM of its own, which gradlew --stop leaves
# running until its idle timeout. Matched as a whole argument of its command
# line, never as text inside another (a shell's -c).
KOTLIN_DAEMON = b"org.jetbrains.kotlin.daemon.KotlinCompileDaemon"
# A Gradle build's client (gradlew's, gradle's): while one runs, Kotlin's
# daemons are in use (the user, 2026-12-01: "só pode estar aberto quando
# estiver sendo usado"). maestro's KotlinDaemons, in Python.
GRADLE_CLIENTS = (b"org.gradle.wrapper.GradleWrapperMain",
                  b"org.gradle.launcher.GradleMain")


# Gradle ran in the build: its last line.
GRADLE_DONE = re.compile(r"^BUILD (SUCCESSFUL|FAILED) in ")


# What Gradle says of itself in the build's output, worth repeating at the
# end: the daemon it used, the configuration it reused, the time, the tasks.
GRADLE_SAID = re.compile(r"Gradle Daemon|Daemons? could not be reused|"
                         r"configuration cache|^BUILD (SUCCESSFUL|FAILED)|"
                         r"actionable tasks")


# A task in Gradle's plain output, with its outcome when it didn't run.
TASK_LINE = re.compile(r"^> Task (\S+)(?: (UP-TO-DATE|FROM-CACHE|NO-SOURCE|"
                       r"SKIPPED))?\s*$")


# A line of a Gradle daemon's log: its time (UTC), level, logger and text.
DAEMON_LINE = re.compile(r"^(\d{4}-\d\d-\d\dT[\d:.]+[+-]\d{4}) \[(\w+)\] "
                         r"\[[\w.$]+\] (.*)$")


# Every build: Gradle at info level, all of it in the APK step's own log
# (ApkOutput) and its gist on the screen (the user's request of 2026-11-20).
INFO_GRADLE = ("-Dorg.gradle.logging.level=info",)


# --verbose: Gradle at info (each Maven download is logged then), every
# deprecation, and whole stack traces.
VERBOSE_GRADLE = ("-Dorg.gradle.logging.level=info",
                  "-Dorg.gradle.warning.mode=all",
                  "-Dorg.gradle.logging.stacktrace=all")


class Gradle:
    """The APK's Java side for one target: what it builds with, its Gradle
    daemons, the Maven libraries it resolved."""

    def __init__(self, target: Target) -> None:
        self.target = target
        self.android_build = target.build_dir / "android-build"

    @staticmethod
    def properties(path: Path) -> dict[str, str]:
        """A .properties file's key=value lines; {} when there is none."""
        try:
            text = path.read_text(errors="replace")
        except OSError:
            return {}
        pairs: dict[str, str] = {}
        for line in text.splitlines():
            line = line.strip()
            if line and not line.startswith(("#", "!")) and "=" in line:
                key, value = line.split("=", 1)
                pairs[key.strip()] = value.strip()
        return pairs

    def report(self, verbose: bool) -> None:
        """The step java: what the Java side builds with, the JDK, Gradle,
        the Maven repositories and libraries, and Gradle's settings as they
        apply."""
        with step("java"):
            java_home = os.environ.get("JAVA_HOME", "")
            java = str(Path(java_home, "bin/java")) if java_home else "java"
            print(f"JAVA_HOME={java_home or '(unset: the default java)'}")
            _, out = capture([java, "-version"], timeout=60)
            for line in out.strip().splitlines():
                print(f"  {line}")
            wrapper = self.properties(
                Path("android/gradle/wrapper/gradle-wrapper.properties"))
            url = wrapper.get("distributionUrl", "").replace("\\:", ":")
            print(f"gradle: {url.rsplit('/', 1)[-1] or '(no wrapper)'}")
            gradle_file = GRADLE_FILE.read_text(errors="replace")
            repositories = sorted(set(REPOSITORY.findall(gradle_file)))
            print(f"maven repositories: {', '.join(repositories) or '(none)'}")
            for kind, coordinate in MAVEN_LINE.findall(gradle_file):
                print(f"  {kind:<14} {coordinate}")
            project = self.properties(self.android_build /
                                      "gradle.properties")
            user = self.properties(GRADLE_HOME / "gradle.properties")
            print("gradle settings (~/.gradle wins over the project's):")
            for key in GRADLE_KEYS:
                if key in user:
                    print(f"  {key}={user[key]}  (~/.gradle)")
                elif key in project:
                    print(f"  {key}={project[key]}  (project)")
            if verbose:
                print(f"GRADLE_OPTS={os.environ.get('GRADLE_OPTS', '')}")

    @staticmethod
    def summary(lines: list[str], since: float,
                output: ApkOutput | None = None, shown: int = 30) -> None:
        """The step `gradle and java` after a build of the APK (the user's
        request of 2026-11-20): what Gradle did, from the build's output,
        and what its daemon's JVM logged meanwhile (its log in
        ~/.gradle/daemon; here without the DEBUG lines, whole in
        output.java_path): which JVM and heap, a daemon reused or started,
        the memory it ran short of, its errors. Then where the two logs
        are."""
        with step("gradle and java"):
            if not any(GRADLE_DONE.search(line) for line in lines):
                print("  Gradle didn't run: the APK was up to date (nothing "
                      "changed since its last build)")
                return
            Gradle.report_run(lines, since, output, shown)
            if output is not None:
                print(f"gradle's log (info level): {output.path}")
                if output.java_path.exists():
                    print(f"java's log (the daemon, every level): "
                          f"{output.java_path}")

    @staticmethod
    def report_run(lines: list[str], since: float,
                   output: ApkOutput | None, shown: int) -> None:
        """summary()'s report once Gradle ran: its tasks by outcome, and its
        daemon's log during the build (whole into output.java_path)."""
        tasks = [TASK_LINE.match(line) for line in lines]
        outcomes: dict[str, int] = {}
        for found in tasks:
            if found is not None:
                outcome = found.group(2) or "EXECUTED"
                outcomes[outcome] = outcomes.get(outcome, 0) + 1
        for line in lines:
            if GRADLE_SAID.search(line):
                print(f"  {line.strip()}")
        if outcomes:
            print("  tasks: " + ", ".join(
                f"{count} {outcome.lower()}"
                for outcome, count in sorted(outcomes.items())))
        ran = [found.group(1) for found in tasks
               if found is not None and not found.group(2)]
        if ran:
            print(f"  ran: {' '.join(ran)}")
        logs = sorted(GRADLE_HOME.glob("daemon/*/daemon-*.out.log"),
                      key=lambda path: path.stat().st_mtime)
        if not logs or logs[-1].stat().st_mtime < since:
            print("  (no daemon log written during this build)")
            return
        print(f"daemon (the JVM): {logs[-1]}")
        whole: list[str] = []  # Every level, for the java log.
        said: list[str] = []  # Without DEBUG, for the screen.
        keep = False
        for line in logs[-1].read_text(errors="replace").splitlines():
            found = DAEMON_LINE.match(line)
            if found is None:
                # A stack trace's or a message's next line: its line's.
                if keep:
                    whole.append(line)
                continue
            try:
                when = datetime.strptime(found.group(1),
                                         "%Y-%m-%dT%H:%M:%S.%f%z")
            except ValueError:
                keep = False
                continue
            keep = when.timestamp() >= since
            if not keep:
                continue
            whole.append(line)
            if found.group(2) != "DEBUG":
                said.append(f"  {when.astimezone():%H:%M:%S} "
                            f"{found.group(2)} {found.group(3)}")
        for line in said[-shown:]:
            print(line[:300])
        if len(said) > shown:
            print(f"  ({len(said) - shown} earlier lines in the java log)")
        if output is not None and whole:
            output.java_path.write_text("\n".join(whole) + "\n",
                                        encoding="utf-8", errors="replace")

    @staticmethod
    def daemon_tail(lines: int = 40) -> None:
        """The end of the newest Gradle daemon log: the JVM's own errors
        (out of memory, a crash) land there, not in the build's output."""
        logs = sorted(GRADLE_HOME.glob("daemon/*/daemon-*.out.log"),
                      key=lambda path: path.stat().st_mtime)
        if not logs:
            return
        print(f"\n==> {logs[-1]} (its last {lines} lines)")
        text = logs[-1].read_text(errors="replace").splitlines()
        for line in text[-lines:]:
            print(f"  {line}")

    def stop(self) -> None:
        """Gradle's daemons stopped before the C++ checks: idle, one keeps
        its heap (-Xmx1536m in ~/.gradle/gradle.properties) for the idle
        timeout, 10 minutes, right while the checks need about 700 MB a file
        (on 2026-10-25 lmkd killed Termux there). The next build starts one
        again."""
        if not (self.android_build / "gradlew").exists():
            return
        try:
            done = subprocess.run(["./gradlew", "--stop"],
                                  cwd=self.android_build,
                                  capture_output=True, text=True,
                                  errors="replace", timeout=120, check=False)
        except subprocess.TimeoutExpired:
            print("(gradle --stop took over 2 minutes: left as it is)")
            return
        said = (done.stdout + done.stderr).strip().splitlines()
        print(f"gradle: {said[-1] if said else f'--stop gave {done.returncode}'}")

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

    def maven_tree(self) -> None:
        """--verbose: the Maven libraries as Gradle resolved them, every
        version and what pulled it in, into logs/; the direct ones shown."""
        out = LOGS / f"maven-{self.target.preset}.txt"
        with step("maven (resolved libraries)"):
            code, lines = stream(
                ["./gradlew", "-q", "--no-configuration-cache",
                 "dependencies", "--configuration", "releaseRuntimeClasspath"],
                show=lambda line: line.startswith(("+--- ", "\\--- ")),
                cwd=self.android_build)
            LOGS.mkdir(exist_ok=True)
            out.write_text("".join(lines))
            print(f"the whole tree: {out}")
            if code != 0:
                raise Failure("gradlew dependencies failed (see above)")
