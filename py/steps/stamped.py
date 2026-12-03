"""A text stream that starts each line with the time and how long the run has
taken."""

from __future__ import annotations

import io
import re
import time
from datetime import datetime
from pathlib import Path
from typing import TextIO


# The start in a run log's name (RunLog.start's buildApk-<preset>-<stamp>.log).
LOG_STAMP = re.compile(r"-(\d{8}-\d{6})\.log$")


def clock(when: float) -> str:
    """when (time.time()) as the hour of the day, HH:MM:SS."""
    return time.strftime("%H:%M:%S", time.localtime(when))


def length(seconds: float) -> str:
    """A duration as m:ss, or h:mm:ss from an hour on."""
    whole = max(0, int(seconds))
    hours, rest = divmod(whole, 3600)
    minutes, secs = divmod(rest, 60)
    if hours:
        return f"{hours}:{minutes:02d}:{secs:02d}"
    return f"{minutes}:{secs:02d}"


class Stamped(io.TextIOBase):
    """Each line written starts with the hour and the run's time so far
    ("06:12:01  0:42  "): the user's request of 2026-11-20, the hour and
    the duration on every line. The run's start comes from its log's name,
    so the front and the worker, two processes, count from the same moment.
    """

    def __init__(self, stream_: TextIO, start: float) -> None:
        super().__init__()
        self._stream = stream_
        self._start = start
        self._at_line_start = True

    @staticmethod
    def start_of(log: Path) -> float:
        """When the run whose log this is began: the stamp in its name, else
        now (a --log-file of another name)."""
        found = LOG_STAMP.search(log.name)
        if found is None:
            return time.time()
        return datetime.strptime(found.group(1), "%Y%m%d-%H%M%S").timestamp()

    def prefix(self) -> str:
        now = time.time()
        return f"{clock(now)} {length(now - self._start):>6}  "

    def write(self, s: str) -> int:
        out: list[str] = []
        for piece in s.splitlines(keepends=True):
            # Blank lines stay blank: they part the steps.
            if self._at_line_start and piece.strip():
                out.append(self.prefix())
            out.append(piece)
            self._at_line_start = piece.endswith("\n")
        self._stream.write("".join(out))
        return len(s)

    def flush(self) -> None:
        self._stream.flush()

    def isatty(self) -> bool:
        return self._stream.isatty()
