"""Where maestro-build is, and running commands from it."""

from __future__ import annotations

import re
import shutil
import subprocess
from dataclasses import dataclass
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# The server's own logs (maestro's self-build), apart from the project's.
LOGS = ROOT / "logs"

ANSI = re.compile(r"\x1b\[[0-9;?]*[A-Za-z]")


class BuildError(Exception):
    """A tool refused or failed; its message goes back to Claude."""


@dataclass(frozen=True)
class Result:
    """A finished command: its exit code and its output (stdout, then
    stderr), stripped."""

    code: int
    out: str

    @property
    def ok(self) -> bool:
        """True when the command exited with 0."""
        return self.code == 0


def run(cmd: list[str], timeout: float = 60, cwd: Path = ROOT) -> Result:
    """Runs cmd and waits for it. Its stdin is /dev/null: the server's own
    stdin is the MCP connection, and a child reading it would corrupt it."""
    try:
        done = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True,
                              timeout=timeout, stdin=subprocess.DEVNULL,
                              check=False, errors="replace")
    except FileNotFoundError:
        return Result(127, f"{cmd[0]}: not found")
    except subprocess.TimeoutExpired:
        return Result(124, f"{' '.join(cmd)}: timed out after {timeout:.0f} s")
    return Result(done.returncode, (done.stdout + done.stderr).strip())


def need(cmd: list[str], timeout: float = 60) -> str:
    """run(), raising BuildError when the command fails."""
    result = run(cmd, timeout)
    if not result.ok:
        raise BuildError(f"`{' '.join(cmd)}` failed ({result.code}): "
                         f"{result.out[-2000:]}")
    return result.out


def on_phone() -> bool:
    """True inside the phone's Fedora container, where `native` reaches
    Termux; False on the PC or in a cloud session."""
    return shutil.which("native") is not None


def strip_ansi(text: str) -> str:
    """text without terminal colour codes."""
    return ANSI.sub("", text)
