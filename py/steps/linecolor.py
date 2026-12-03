"""Colors for the run log's lines on the screen; the log file stays plain."""

from __future__ import annotations

import os
import re
from typing import TextIO

from .stamped import length

# A stamped line (Stamped.prefix): the hour, the run's time, the text.
LINE = re.compile(r"^(\d\d):(\d\d):(\d\d) +(\S+)  (.*?)(\n?)$", re.DOTALL)

RESET = "\033[0m"
DIM = "\033[2m"
BLUE = "\033[34m"
MAGENTA = "\033[35m"
YELLOW = "\033[33m"
RED = "\033[31m"
BOLD_RED = "\033[1;31m"
CYAN = "\033[1;36m"
GREEN = "\033[32m"

ERROR = re.compile(r"\berror\b|\bFAILED\b|\bfailed\b|^(?:buildApk|maestro): ",
                   re.IGNORECASE)
WARNING = re.compile(r"\bwarning\b|^w: ", re.IGNORECASE)


class LineColor:
    """Each stamped line with how long it took since the line before it,
    every column in a color of its own (the user: "separa por cada coluna
    uma cor diferente"): the hour blue, the run's time magenta, the time
    since the line before by how long (under a second dim, up to ten
    yellow, more red), and the text by its kind: a step (==>) cyan, an
    error red, a warning yellow, the end green. The user's request of
    2026-11-20, "cor e duração de cada linha", both of them. The time
    comes from the stamps,
    not from when the line arrives: tail -F reads once a second, and -T
    replays a whole log at once."""

    def __init__(self) -> None:
        self._last: int | None = None

    @staticmethod
    def wanted(stream_: TextIO) -> bool:
        """Colors only on a terminal, and never with NO_COLOR."""
        return stream_.isatty() and "NO_COLOR" not in os.environ

    @staticmethod
    def kind(text: str) -> str:
        """The color of a line's text, "" for none."""
        if text.startswith("==> "):
            return CYAN
        if text.startswith("Done in "):
            return GREEN
        if ERROR.search(text):
            return BOLD_RED
        if WARNING.search(text):
            return YELLOW
        return ""

    @staticmethod
    def took(seconds: int) -> str:
        """+Ns, or +m:ss from a minute on, colored by how long."""
        shown = f"+{seconds}s" if seconds < 60 else f"+{length(seconds)}"
        color = DIM if seconds < 1 else YELLOW if seconds < 10 else RED
        return f"{color}{shown:>6}{RESET}"

    def paint(self, line: str) -> str:
        """line as the screen shows it."""
        found = LINE.match(line)
        if found is None:
            color = self.kind(line.rstrip("\n"))
            if not color:
                return line
            body = line.rstrip("\n")
            return f"{color}{body}{RESET}{line[len(body):]}"
        hours, minutes, secs, run, text, end = found.groups()
        now = int(hours) * 3600 + int(minutes) * 60 + int(secs)
        # The first line has nothing before it; past midnight wraps.
        gap = 0 if self._last is None else (now - self._last) % 86400
        self._last = now
        color = self.kind(text)
        if color:
            text = f"{color}{text}{RESET}"
        return (f"{BLUE}{hours}:{minutes}:{secs}{RESET} "
                f"{MAGENTA}{run:>6}{RESET} "
                f"{self.took(gap)}  {text}{end}")
