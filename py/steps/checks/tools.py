"""The check tools while they run, so a stopped run stops them at once."""

from __future__ import annotations

import os
import subprocess
import threading
from typing import IO

from .astdump import AstDump
from .job import Job


class ToolRunner:
    """Runs the check tools (clangd, clang-tidy, clang-check, the outputs'
    compilers), and stops those running at once when the run stops: a
    clang tool otherwise goes on for its minute or two."""

    def __init__(self) -> None:
        self._running: set[subprocess.Popen[str]] = set()
        self._lock = threading.Lock()
        self._stopping = threading.Event()

    @property
    def stopping(self) -> bool:
        """The run stops: no result of a tool cut short is to be kept."""
        return self._stopping.is_set()

    def stop(self) -> None:
        """The tools running end now."""
        self._stopping.set()
        with self._lock:
            for proc in self._running:
                proc.terminate()

    def _run(self, command: list[str], cwd: str,
             stdout: int | IO[str]) -> tuple[int, str, str]:
        """Runs a tool, known to stop() while it runs; returns its exit code,
        stdout (unless it went to a file) and stderr."""
        with subprocess.Popen(command, cwd=cwd, stdout=stdout,
                              stderr=subprocess.PIPE, text=True,
                              errors="replace") as proc:
            with self._lock:
                self._running.add(proc)
            try:
                out, err = proc.communicate()
            finally:
                with self._lock:
                    self._running.discard(proc)
        return proc.returncode, out or "", err or ""

    def run(self, job: Job, scratch: str) -> tuple[int, str]:
        """Runs a job; returns its exit code and what it printed (its stderr
        alone when its stdout went to the output file)."""
        cwd = job.cwd or scratch
        if job.output is None:
            code, out, err = self._run(job.command, cwd, subprocess.PIPE)
            return code, out + err
        os.makedirs(os.path.dirname(job.output), exist_ok=True)
        part = job.output + ".part"
        with open(part, "w", encoding="utf-8") as sink:
            code, _, err = self._run(job.command, cwd, sink)
        if code == 0 and job.kind == "ast":
            # Its own declarations, readable (AstDump), not clang's raw dump.
            with open(part, encoding="utf-8", errors="replace") as dump, \
                    open(job.output, "w", encoding="utf-8") as out:
                AstDump(job.path, os.getcwd()).filter(dump, out)
            os.remove(part)
        elif code == 0:
            os.replace(part, job.output)
        else:
            os.remove(part)
        return code, err


# The run's: one stop reaches every tool, whichever check started it.
TOOLS = ToolRunner()
