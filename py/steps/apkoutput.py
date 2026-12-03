"""The APK step's output (androiddeployqt, then Gradle) in a file of its own,
and the part of it shown on the screen."""

from __future__ import annotations

import re
import time
from typing import TextIO

from .runlog import LOGS
from .targets import Target


# Where Ninja's APK step starts (Qt's custom command), and any other step:
# the APK's runs alone (Ninja's console pool), so what lies between is its.
APK_STEP = re.compile(r"^\[\d+/\d+\] Creating APK for ")
NINJA_STEP = re.compile(r"^\[\d+/\d+\] ")


# What the screen shows of Gradle at info level: what it shows at its
# default level (the tasks, the result, the daemon), androiddeployqt's own
# lines, and every warning and error; the rest only in the file.
SCREEN = re.compile(
    r"^(> Task |> Configure |BUILD |\d+ actionable tasks|FAILURE|\* What went "
    r"wrong|\* Try|Execution failed|Starting a Gradle Daemon|Generating "
    r"Android Package|  (Input file|Output directory|Application binary|"
    r"Android build platform|Install to device):|Android package built|"
    r"  -- File:|[ew]: )"
    r"|\b([Ww]arning|WARNING|[Ee]rror|ERROR|FAILED|Exception)\b")


# How many of each kind of file stay in logs/, the newest (as run logs).
KEPT = 20


class ApkOutput:
    """While a build streams: the APK step's lines go whole into
    logs/gradle-<preset>-<stamp>.log (Gradle at info level, the user's
    request of 2026-11-20), and the screen gets what Gradle shows at its
    default level, every warning and error; with --verbose, all of it."""

    def __init__(self, target: Target, began: float, verbose: bool) -> None:
        stamp = time.strftime("%Y%m%d-%H%M%S", time.localtime(began))
        self.path = LOGS / f"gradle-{target.preset}-{stamp}.log"
        self.java_path = LOGS / f"java-{target.preset}-{stamp}.log"
        self.verbose = verbose
        self._inside = False
        self._file: TextIO | None = None

    def show(self, line: str) -> bool:
        """stream()'s filter: the line kept in the file while in the APK
        step; whether the screen gets it."""
        if APK_STEP.match(line):
            self._inside = True
        elif self._inside and NINJA_STEP.match(line):
            self._inside = False
        if not self._inside:
            return True
        if self._file is None:
            LOGS.mkdir(exist_ok=True)
            self._file = self.path.open("w", encoding="utf-8",
                                        errors="replace")
        self._file.write(line)
        return self.verbose or not line.strip() or bool(SCREEN.search(line))

    def close(self) -> bool:
        """The file closed and the old ones gone; whether there was an APK
        step."""
        if self._file is None:
            return False
        self._file.close()
        self._file = None
        for kind in ("gradle", "java"):
            found = sorted(LOGS.glob(f"{kind}-*.log"),
                           key=lambda path: path.stat().st_mtime)
            for old in found[:-KEPT]:
                old.unlink(missing_ok=True)
        return True

    def tail(self, lines: int = 60) -> None:
        """The file's last lines: a failed APK step's whole story, which the
        screen showed only in part."""
        if not self.path.exists():
            return
        text = self.path.read_text(errors="replace").splitlines()
        print(f"\n==> {self.path} (its last {lines} lines)")
        for line in text[-lines:]:
            print(f"  {line}")
