"""The project maestro builds and its runs, read the way maestro reads them
(src/project/project.cpp, src/core/settings.cpp, src/run/runs.cpp), without the program: the
remembered project in maestro.yaml, its logs/buildApk-*.log and the .pid
each worker writes."""

from __future__ import annotations

import os
import signal
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Any, cast

import yaml

from .repo import BuildError, strip_ansi

LOGS = "logs"
PREFIX = "buildApk-"
# The worker's mark on its command line (src/run/runs.cpp, kWorkerMark): a pid
# file left by a dead run may name a pid reused by something else.
WORKER_MARK = b"--native-rerun"
TERMUX_HOME = Path("/data/data/com.termux/files/home")
# The most a log read returns at once.
MAX_LINES = 400


def config_files(env: dict[str, str] | None = None) -> list[Path]:
    """Where maestro.yaml may be, first match wins: maestro's own rule
    (`$XDG_CONFIG_HOME/maestro`, else `$HOME/.config/maestro`), then
    Termux's home, where the native maestro keeps it when this server runs
    in the proot."""
    env = dict(os.environ) if env is None else env
    found: list[Path] = []
    if env.get("XDG_CONFIG_HOME"):
        found.append(Path(env["XDG_CONFIG_HOME"]) / "maestro" / "maestro.yaml")
    if env.get("HOME"):
        found.append(Path(env["HOME"]) / ".config" / "maestro" /
                     "maestro.yaml")
    found.append(TERMUX_HOME / ".config" / "maestro" / "maestro.yaml")
    return found


def load_config(env: dict[str, str] | None = None) -> tuple[Path | None,
                                                           dict[str, Any]]:
    """The first maestro.yaml that exists and what it says ({} if none)."""
    for file in config_files(env):
        if file.is_file():
            text = file.read_text(encoding="utf-8")
            data: object = yaml.safe_load(text) or {}
            if not isinstance(data, dict):
                raise BuildError(f"{file}: not a YAML mapping")
            return file, cast(dict[str, Any], data)
    return None, {}


def project(env: dict[str, str] | None = None) -> Path:
    """The project: $MAESTRO_PROJECT, else the remembered one."""
    env = dict(os.environ) if env is None else env
    only = env.get("MAESTRO_PROJECT")
    if only:
        folder = Path(only).expanduser()
    else:
        file, config = load_config(env)
        named = str(config.get("project") or "")
        if not named:
            raise BuildError(
                "no project remembered" + (f" in {file}" if file else "") +
                ": `maestro change proj -C <folder>` names one, or set "
                "MAESTRO_PROJECT")
        folder = Path(named)
    if not (folder / "CMakePresets.json").is_file():
        raise BuildError(f"{folder}: no CMakePresets.json, not a project")
    return folder


def by_age(folder: Path, suffix: str) -> list[Path]:
    """The run files with suffix, newest first (same moment: by name), as
    Runs::files orders them."""
    if not folder.is_dir():
        return []
    files = [p for p in folder.iterdir()
             if p.name.startswith(PREFIX) and p.name.endswith(suffix)]
    return sorted(files, key=lambda p: (p.stat().st_mtime, p.name),
                  reverse=True)


def read_pid(file: Path) -> int | None:
    """The pid a worker wrote as it started, or None."""
    try:
        pid = int(file.read_text(encoding="ascii").strip())
    except (OSError, ValueError):
        return None
    return pid if pid > 0 else None


def is_worker(cmdline: bytes) -> bool:
    """True when a /proc cmdline has the worker's mark as one argument."""
    return WORKER_MARK in cmdline.split(b"\0")


def worker_alive(pid: int, proc: Path = Path("/proc")) -> bool:
    """True when pid is still a maestro worker (the proot sees Termux's
    processes)."""
    try:
        return is_worker((proc / str(pid) / "cmdline").read_bytes())
    except OSError:
        return False


@dataclass(frozen=True)
class LiveRun:
    """A run whose worker is alive."""

    pid: int
    log: Path


def live_runs(folder: Path, proc: Path = Path("/proc")) -> list[LiveRun]:
    """The runs of the project whose worker is alive, newest first."""
    found: list[LiveRun] = []
    for pid_file in by_age(folder / LOGS, ".pid"):
        pid = read_pid(pid_file)
        if pid is not None and worker_alive(pid, proc):
            found.append(LiveRun(pid, pid_file.with_suffix(".log")))
    return found


def newest_log(folder: Path) -> Path | None:
    """The project's newest run log."""
    logs = by_age(folder / LOGS, ".log")
    return logs[0] if logs else None


def read_log(log: Path, offset: int = 0,
             lines: int = 60) -> dict[str, object]:
    """The log from byte offset on (the last `lines` of it at most), and the
    offset to pass next time: `maestro tail` without holding a terminal.
    offset 0 starts from the end's last lines; an offset past the end (the
    log was replaced) starts over."""
    size = log.stat().st_size
    lines = max(1, min(lines, MAX_LINES))
    start = offset if 0 < offset <= size else 0
    with open(log, "rb") as file:
        file.seek(start)
        text = strip_ansi(file.read().decode("utf-8", "replace"))
    chunk = text.splitlines()
    return {"log": str(log), "next_offset": size,
            "skipped_lines": max(0, len(chunk) - lines),
            "lines": chunk[-lines:],
            "modified": time.strftime("%Y-%m-%d %H:%M:%S",
                                      time.localtime(log.stat().st_mtime))}


def stop(folder: Path, proc: Path = Path("/proc")) -> str:
    """`maestro stop` without the program: SIGTERM to the newest live
    worker's process group (Runs::stop_worker). The worker undoes its boost
    itself as it stops."""
    for run in live_runs(folder, proc):
        try:
            os.killpg(run.pid, signal.SIGTERM)
        except OSError as error:
            raise BuildError(f"can't stop {run.pid}: {error}") from error
        return f"stopping the run of {run.log} (run_log shows its end)"
    raise BuildError("no run going on")
