"""Each run's log: everything printed also goes to logs/."""

from __future__ import annotations

import subprocess
import sys
import time
from pathlib import Path
from typing import TextIO

from .common import stream
from .linecolor import LineColor
from .stamped import Stamped
from .targets import Target
from .tee import Tee

LOGS = Path("logs")  # One file per run (gitignored), the newest RUN_LOGS kept.


RUN_LOGS = 20


class RunLog:
    """The run's log: the front starts the file and the worker, handed its
    path (--run-log), goes on in it, so one run has one log."""

    # The run log open now and the streams before it.
    _open: dict[str, TextIO] = {}

    @classmethod
    def start(cls, target: Target, path: Path | None = None,
              fresh: bool = True) -> Path:
        """Everything this run prints, also into its log (logs/, or
        --log-file); old ones go. Returns the log's path."""
        LOGS.mkdir(exist_ok=True)
        if path is None:
            stamp = time.strftime("%Y%m%d-%H%M%S")
            path = LOGS / f"buildApk-{target.preset}-{stamp}.log"
        path.parent.mkdir(parents=True, exist_ok=True)
        log = path.open("w" if fresh else "a", encoding="utf-8",
                        errors="replace")
        cls._open.update(log=log, stdout=sys.stdout, stderr=sys.stderr)
        start = Stamped.start_of(path)
        sys.stdout = Stamped(Tee(sys.stdout, log), start)
        sys.stderr = Stamped(Tee(sys.stderr, log), start)
        runs = sorted(LOGS.glob("buildApk-*.log"),
                      key=lambda found: found.stat().st_mtime)
        for old in runs[:-RUN_LOGS]:
            old.unlink(missing_ok=True)
        return path

    @classmethod
    def stop(cls) -> None:
        """Back to the plain streams; the run log closed (the worker goes
        on)."""
        if "log" not in cls._open:
            return
        sys.stdout.flush()
        sys.stderr.flush()
        sys.stdout, sys.stderr = cls._open["stdout"], cls._open["stderr"]
        cls._open.pop("log").close()

    @staticmethod
    def newest() -> Path | None:
        """The newest run's log in logs/, if any."""
        logs = sorted(LOGS.glob("buildApk-*.log"),
                      key=lambda found: found.stat().st_mtime)
        return logs[-1] if logs else None

    @staticmethod
    def follow(path: Path, colored: bool = False) -> None:
        """A log file as it grows, until Ctrl+C; a run's log (colored) with
        LineColor's colors on a terminal."""
        print(f"\n==> {path}; Ctrl+C to stop", flush=True)
        args = ["tail", "-n", "+1", "-F", str(path)]
        try:
            if not (colored and LineColor.wanted(sys.stdout)):
                stream(args)
                return
            colors = LineColor()
            with subprocess.Popen(args, stdout=subprocess.PIPE, text=True,
                                  errors="replace") as tail:
                assert tail.stdout is not None
                for line in tail.stdout:
                    sys.stdout.write(colors.paint(line))
                    sys.stdout.flush()
        except KeyboardInterrupt:
            print()
