"""The run log's stamps (the hour and the run's time on every line) and the
step `gradle and java` (stdlib unittest).

Run from the project's root, on either side:
  uv run --project maestro/py python -m unittest discover -s tests -t .
  (in maestro/py)
"""

from __future__ import annotations

import io
import os
import re
import tempfile
import time
import unittest
from contextlib import redirect_stdout
from datetime import datetime, timezone
from pathlib import Path
from unittest import mock

from steps import apkoutput, gradle
from steps.apkoutput import ApkOutput
from steps.gradle import Gradle
from steps.stamped import Stamped, length


STAMP = re.compile(r"^\d\d:\d\d:\d\d +\d+:\d\d  ")


class StampedTest(unittest.TestCase):

    def test_every_line_starts_with_the_hour_and_the_runs_time(self) -> None:
        out = io.StringIO()
        stamped = Stamped(out, time.time() - 75)
        stamped.write("==> boost\nfroze 3 apps")
        stamped.write(" (a, b, c)\n\n==> boost: 5.6 s\n")
        lines = out.getvalue().splitlines()
        self.assertEqual(len(lines), 4)
        for line in (lines[0], lines[1], lines[3]):
            self.assertRegex(line, STAMP)
            self.assertIn(" 1:15  ", line)
        # A line written in pieces is stamped once; blank lines stay blank.
        self.assertTrue(lines[1].endswith("froze 3 apps (a, b, c)"))
        self.assertEqual(lines[2], "")

    def test_the_start_comes_from_the_logs_name(self) -> None:
        start = Stamped.start_of(
            Path("logs/buildApk-android-20261120-061119.log"))
        self.assertEqual(datetime.fromtimestamp(start),
                         datetime(2026, 11, 20, 6, 11, 19))

    def test_lengths(self) -> None:
        self.assertEqual(length(7), "0:07")
        self.assertEqual(length(666), "11:06")
        self.assertEqual(length(3725), "1:02:05")


class GradleSummaryTest(unittest.TestCase):

    def test_tasks_and_the_daemons_log_of_this_build(self) -> None:
        build = [
            "Starting a Gradle Daemon, 2 incompatible and 1 stopped Daemons "
            "could not be reused, use --status for details\n",
            "> Task :preBuild UP-TO-DATE\n",
            "> Task :mergeReleaseNativeLibs\n",
            "> Task :desugarReleaseFileDependencies FROM-CACHE\n",
            "> Task :packageRelease\n",
            "BUILD SUCCESSFUL in 33s\n",
            "42 actionable tasks: 3 executed, 1 from cache, 38 up-to-date\n",
        ]
        since = time.time() - 60

        def stamp(seconds_ago: float) -> str:
            when = datetime.fromtimestamp(time.time() - seconds_ago,
                                          timezone.utc)
            return when.strftime("%Y-%m-%dT%H:%M:%S.000+0000")

        with tempfile.TemporaryDirectory() as home:
            daemon = Path(home, "daemon/9.8.1")
            daemon.mkdir(parents=True)
            Path(daemon, "daemon-1.out.log").write_text(
                f"{stamp(3600)} [INFO] [org.gradle.Old] an older build\n"
                f"{stamp(30)} [DEBUG] [org.gradle.X] noise\n"
                f"{stamp(20)} [INFO] [org.gradle.launcher.daemon.server."
                "Daemon] start() called on daemon - javaHome=/jdk-25\n"
                f"{stamp(10)} [LIFECYCLE] [org.gradle.launcher.daemon.server."
                "DaemonStateCoordinator] Daemon will be stopped at the end\n")
            with mock.patch.object(gradle, "GRADLE_HOME", Path(home)):
                out = io.StringIO()
                with redirect_stdout(out):
                    Gradle.summary(build, since)
        said = out.getvalue()
        self.assertIn("==> gradle and java", said)
        self.assertIn("2 incompatible and 1 stopped", said)
        self.assertIn("BUILD SUCCESSFUL in 33s", said)
        self.assertIn("tasks: 2 executed, 1 from-cache, 1 up-to-date", said)
        self.assertIn("ran: :mergeReleaseNativeLibs :packageRelease", said)
        self.assertIn("javaHome=/jdk-25", said)
        self.assertIn("Daemon will be stopped", said)
        self.assertNotIn("noise", said)
        self.assertNotIn("an older build", said)

    def test_the_apk_steps_logs(self) -> None:
        build = [
            "[2/3] Copying MediaPlayerApp binary to apk folder\n",
            "[3/3] Creating APK for MediaPlayerApp\n",
            "Generating Android Package\n",
            "Resolved dependency androidx.core:core:1.19.1\n",
            "> Task :packageRelease\n",
            "Foo.java:19: warning: [serial] no serialVersionUID\n",
            "BUILD SUCCESSFUL in 19s\n",
        ]
        with tempfile.TemporaryDirectory() as folder:
            logs = Path(folder, "logs")
            daemon = Path(folder, "daemon/9.8.1")
            daemon.mkdir(parents=True)
            now = datetime.now(timezone.utc).strftime(
                "%Y-%m-%dT%H:%M:%S.000+0000")
            Path(daemon, "daemon-2.out.log").write_text(
                f"{now} [DEBUG] [org.gradle.X] a debug line\n"
                f"{now} [ERROR] [org.gradle.Y] it broke\n"
                "\tat org.gradle.Y.run(Y.java:1)\n")
            target = mock.Mock(preset="android")
            with mock.patch.object(apkoutput, "LOGS", logs), \
                    mock.patch.object(gradle, "GRADLE_HOME", Path(folder)):
                output = ApkOutput(target, time.time() - 5, verbose=False)
                screen = [line for line in build if output.show(line)]
                self.assertTrue(output.close())
                out = io.StringIO()
                with redirect_stdout(out):
                    Gradle.summary(build, time.time() - 5, output)
                gradle_log = output.path.read_text()
                java_log = output.java_path.read_text()
        # The screen: the steps, the tasks, warnings, the result; not the
        # info lines, which the file keeps.
        self.assertNotIn("Resolved dependency androidx.core:core:1.19.1\n",
                         screen)
        self.assertIn("> Task :packageRelease\n", screen)
        self.assertIn("Foo.java:19: warning: [serial] no serialVersionUID\n",
                      screen)
        self.assertIn("[2/3] Copying MediaPlayerApp binary to apk folder\n",
                      screen)
        self.assertIn("Resolved dependency", gradle_log)
        self.assertNotIn("Copying MediaPlayerApp", gradle_log)
        # The java log keeps every level and the stack trace's lines.
        self.assertIn("a debug line", java_log)
        self.assertIn("\tat org.gradle.Y.run(Y.java:1)", java_log)
        self.assertIn("gradle's log (info level):", out.getvalue())
        self.assertIn("java's log (the daemon, every level):", out.getvalue())
        self.assertNotIn("a debug line", out.getvalue())

    def test_says_so_when_gradle_didnt_run(self) -> None:
        out = io.StringIO()
        with redirect_stdout(out):
            Gradle.summary(["[1/2] clang-format on the sources\n"], 0)
        self.assertIn("==> gradle and java", out.getvalue())
        self.assertIn("Gradle didn't run: the APK was up to date",
                      out.getvalue())


if __name__ == "__main__":
    os.chdir(Path(__file__).resolve().parents[2])
    unittest.main()
