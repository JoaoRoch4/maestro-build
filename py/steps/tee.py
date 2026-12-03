"""A text stream that also writes a log file."""

from __future__ import annotations

import io
from typing import TextIO


class Tee(io.TextIOBase):
    """A text stream that also goes to a log file (the run's)."""

    def __init__(self, stream_: TextIO, log: TextIO) -> None:
        super().__init__()
        self._stream = stream_
        self._log = log

    def write(self, s: str) -> int:
        self._log.write(s)
        return self._stream.write(s)

    def flush(self) -> None:
        self._log.flush()
        self._stream.flush()

    def isatty(self) -> bool:
        return self._stream.isatty()
