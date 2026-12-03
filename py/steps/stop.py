"""Stopping a run: its worker's whole process group."""

from __future__ import annotations

import subprocess
import sys
import time
from pathlib import Path

from .common import native, native_python
from .runlog import LOGS

# Run by Termux's Python (argv[1]: the worker's pid): a SIGTERM to its
# process group, only if that pid is still a worker (a .pid file left by a
# killed run may name a pid reused since). Not the shell's kill: Termux's sh
# is dash, whose kill takes neither "--" nor a negative pid ("Illegal
# number: -"), so the stop the front printed until 2026-10-25 never worked.
KILL_GROUP = """\
import os, signal, sys
pid = int(sys.argv[1])
try:
    with open(f"/proc/{pid}/cmdline", "rb") as cmdline:
        if b"--native-rerun" not in cmdline.read():
            sys.exit(3)
    os.killpg(pid, signal.SIGTERM)
except (OSError, ProcessLookupError):
    sys.exit(3)
"""


class RunStopper:
    """Stops a run: a SIGTERM to its worker's process group (its pid, in
    <log>.pid, is the group's: it leads a session of its own), so ninja,
    the compilers and the check tools stop with it; the worker's handler
    undoes the boost."""

    @staticmethod
    def stop(run_log: Path, wait: bool = True) -> bool:
        """The run of run_log; False when it had no worker to stop. With
        wait, a moment for the worker to write its pid first."""
        pid_file = run_log.with_suffix(".pid")
        for _ in range(50 if wait else 1):  # Written as the worker starts.
            if pid_file.exists():
                break
            time.sleep(0.2)
        try:
            pid = int(pid_file.read_text().strip())
        except (OSError, ValueError):
            return False
        done = subprocess.run(native(native_python(), "-c", KILL_GROUP,
                                     str(pid)),
                              stdin=subprocess.DEVNULL, capture_output=True,
                              check=False)
        return done.returncode == 0

    @classmethod
    def stop_newest(cls) -> int:
        """--stop: the newest run that still has a worker, stopped; the exit
        code."""
        for pid_file in sorted(LOGS.glob("buildApk-*.pid"),
                               key=lambda path: path.stat().st_mtime,
                               reverse=True):
            if cls.stop(pid_file.with_suffix(".log"), wait=False):
                print(f"stopping the run of {pid_file.with_suffix('.log')} "
                      "(maestro tail shows its end)")
                return 0
        print("maestro: no run going on", file=sys.stderr)
        return 1
