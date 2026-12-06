"""Building maestro itself without maestro: CLAUDE.md's chain, natively in
Termux through `native` (the tests' own build and ctest, then the program's
build and install, all joined by &&), started in the background and read
from its log. One heavy job at a time, nothing when the phone is hot."""

from __future__ import annotations

import os
import re
import shlex
import subprocess
import time
from pathlib import Path

from . import phone, project
from .repo import LOGS, ROOT, BuildError, on_phone, strip_ansi

BUILD_DIR = "build-termux"
# The tests' own build (the user, 2026-12-06: "todos os testes tem que ter
# build propria"): the preset termux-tests, MAESTRO_TESTS on.
TESTS_DIR = "build-termux-tests"
# CLAUDE.md: -j 3 on the phone (lmkd kills Termux when memory runs out).
JOBS = 3
PREFIX = "self-"
# The wrapper's last line, so the status knows how the chain ended.
EXIT_LINE = re.compile(r"^== exit (\d+)$", re.M)
LABEL = re.compile(r"^[A-Za-z0-9_.-]+$")


def chain(configure: bool, test: bool, install: bool,
          label: str | None) -> str:
    """The command `native` runs, always chained with && (CLAUDE.md, rule 5:
    an install after a failed build copies the old binary)."""
    if label is not None and not LABEL.match(label):
        raise BuildError(f"label must be a ctest label (got {label!r})")
    if install and not test:
        raise BuildError("an install goes after the tests (CLAUDE.md): "
                         "install=true needs test=true")
    if install and label:
        raise BuildError("an install goes after every test, not one label")
    steps: list[str] = []
    if test:
        steps += [configured(TESTS_DIR, "termux-tests", configure),
                  f"cmake --build {TESTS_DIR} -j {JOBS}",
                  f"ctest --test-dir {TESTS_DIR} -j {JOBS} --no-tests=error"
                  + (f" -L {label}" if label else "")]
    if install or not test:
        steps += [configured(BUILD_DIR, "termux", configure),
                  f"cmake --build {BUILD_DIR} -j {JOBS}"]
    if install:
        steps.append(f"cmake --install {BUILD_DIR}")
    return " && ".join(steps)


def configured(folder: str, preset: str, configure: bool) -> str:
    """A folder's configure: always with configure, else only when it has no
    cache yet (as `maestro self` does)."""
    if configure:
        return f"cmake --preset {preset}"
    return f"{{ test -f {folder}/CMakeCache.txt || cmake --preset {preset}; }}"


def logs() -> list[Path]:
    """This server's self-build logs, newest first."""
    if not LOGS.is_dir():
        return []
    return sorted(LOGS.glob(f"{PREFIX}*.log"),
                  key=lambda p: (p.stat().st_mtime, p.name), reverse=True)


def alive(log: Path) -> int | None:
    """The pid of the wrapper that writes log, while it lives."""
    pid = project.read_pid(log.with_suffix(".pid"))
    if pid is None:
        return None
    try:
        cmdline = Path(f"/proc/{pid}/cmdline").read_bytes()
    except OSError:
        return None
    return pid if str(log).encode() in cmdline else None


def start(configure: bool = False, test: bool = True, install: bool = True,
          label: str | None = None,
          ignore_heat: bool = False) -> dict[str, object]:
    """Starts the chain in the background and returns its log."""
    command = chain(configure, test, install, label)
    if not on_phone():
        raise BuildError("no `native` here: maestro's real build is Termux's "
                         "(clang 23 + libc++). From the cloud, maestro.yml "
                         "on a branch (cloud_dispatch) proves the Linux "
                         "build only")
    for log in logs():
        if alive(log):
            raise BuildError(f"a self-build is already running ({log})")
    try:
        running = project.live_runs(project.project())
    except BuildError:
        running = []
    if running:
        raise BuildError(f"a project build is running ({running[0].log}): "
                         "one heavy job at a time")
    warnings: list[str] = []
    state = phone.state()
    if not state.heavy_ok():
        if not ignore_heat:
            raise BuildError("not now: " + "; ".join(state.problems) +
                             ". Propose it for later; ignore_heat=true only "
                             "when the user says so")
        warnings += state.problems
    LOGS.mkdir(exist_ok=True)
    log = LOGS / f"{PREFIX}{time.strftime('%Y%m%d-%H%M%S')}.log"
    wrapper = (f"native sh -c {shlex.quote(command)} < /dev/null; "
               f"echo \"== exit $?\"")
    with open(log, "w", encoding="utf-8") as out:
        out.write(f"== {command}\n")
        out.flush()
        # Its own session: the build outlives this server. The log's path
        # is the wrapper's last argument, how alive() knows it again.
        child = subprocess.Popen(["sh", "-c", wrapper, "sh", str(log)],
                                 cwd=ROOT, stdin=subprocess.DEVNULL,
                                 stdout=out, stderr=subprocess.STDOUT,
                                 start_new_session=True,
                                 env=os.environ.copy())
    log.with_suffix(".pid").write_text(f"{child.pid}\n", encoding="ascii")
    return {"started": command, "log": str(log), "warnings": warnings,
            "next": "self_build_status follows it"}


def status(offset: int = 0, lines: int = 60) -> dict[str, object]:
    """The newest self-build: running or its exit code, and its log."""
    found = logs()
    if not found:
        return {"log": None, "running": False}
    log = found[0]
    text = strip_ansi(log.read_text(errors="replace"))
    ended = EXIT_LINE.findall(text)
    return project.read_log(log, offset, lines) | {
        "running": alive(log) is not None,
        "exit_code": int(ended[-1]) if ended else None}
