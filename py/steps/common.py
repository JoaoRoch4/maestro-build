"""What every step uses: Termux's paths, running a command, the free memory."""

from __future__ import annotations

import os
import shutil
import subprocess
import sys
import time
from collections.abc import Callable
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path


# Parallel compile jobs: one per this much free memory, within these bounds
# (see build_jobs()).
JOB_MEMORY_MB = 700


MIN_JOBS, MAX_JOBS = 2, 4


PREFIX = "/data/data/com.termux/files/usr"


TERMUX_HOME = "/data/data/com.termux/files/home"


# On the PC: the presets pc-* read these (CLAUDE.md, "The Fedora PC"); the
# graphical session loads the file, a shell or SSH doesn't.
PC_ENVIRONMENT = Path.home() / ".config/environment.d/qtmediaplayer.conf"


# On the PC apksigner is in the SDK's build-tools, not on PATH: the version the
# presets pin (QT_ANDROID_SDK_BUILD_TOOLS_REVISION).
PC_BUILD_TOOLS = "37.0.0"


# Termux's tools first: am and termux-battery-status call
# getprop, which breaks when the container's /bin comes first.
TERMUX_PATH = f"PATH={PREFIX}/bin:/system/bin"


# The JDK Gradle and androiddeployqt run on (JAVA_HOME): Termux's openjdk-25,
# the LTS the cloud build uses too, while Termux's default java stays 21 for
# its other projects. The APK's Java target is still 17 (Qt's template).
JDK = Path(f"{PREFIX}/lib/jvm/java-25-openjdk")


class Failure(Exception):
    """A step failed; the message says which and why."""


@contextmanager
def step(name: str) -> Generator[None, None, None]:
    """Prints the step's name, then how long it took."""
    print(f"\n==> {name}", flush=True)
    start = time.monotonic()
    yield
    print(f"==> {name}: {time.monotonic() - start:.1f} s", flush=True)


def stream(args: list[str],
           show: Callable[[str], bool] = lambda _: True,
           cwd: Path | None = None) -> tuple[int, list[str]]:
    """Runs args, printing the lines `show` accepts; returns code and output."""
    lines: list[str] = []
    with subprocess.Popen(args, cwd=cwd, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True,
                          errors="replace") as proc:
        assert proc.stdout is not None
        for line in proc.stdout:
            lines.append(line)
            if show(line):
                print(line, end="", flush=True)
    return proc.returncode, lines


def capture(args: list[str], timeout: float = 60) -> tuple[int, str]:
    """Runs args quietly; returns code and output (code 124 on timeout)."""
    try:
        done = subprocess.run(args, capture_output=True, text=True,
                              errors="replace", timeout=timeout, check=False)
    except subprocess.TimeoutExpired:
        return 124, ""
    except FileNotFoundError:  # Termux:API's tools, say, on the PC.
        return 127, f"{args[0]}: not found"
    return done.returncode, done.stdout + done.stderr


# maestro's steps not in C++ yet (py/, the user's choice of
# 2026-12-01): a uv project of its own on Python 3.15, never ./buildApk.py nor
# its ELF. maestro runs this script, and the front runs it again as the
# worker.
MAIN = Path(__file__).resolve().parent.parent / "main.py"


def running_natively() -> bool:
    """Whether this runs in native Termux (maestro's own Python 3.15, built
    there) rather than in the container or on the PC. Its sys.platform is
    "linux" (built natively, not cross-compiled for Android), but it has
    sys.getandroidapilevel(), as every CPython built against Bionic does."""
    return hasattr(sys, "getandroidapilevel")


def on_pc() -> bool:
    """Whether this runs on the Fedora PC rather than on the phone: no
    Termux under it (natively or in its Fedora container, which sees Termux's
    folders too) and no `native` to reach it. There every command runs here
    as it is, with the presets pc-* (2026-11-10, the user's request: "faça o
    buildapk saber quando ele não está no termux para não dar erro de
    native")."""
    return (not running_natively() and not Path(PREFIX).is_dir() and
            shutil.which("native") is None)


def on_windows() -> bool:
    """Whether this PC runs Windows rather than Linux (the user's dual boot,
    2026-11-10: "faça ele diferenciar win de lin"). The presets pc-* are
    Linux's (host triplet x64-linux, Qt's gcc_64, /opt/Qt), and the run
    itself uses tail -F, sessions and process groups: none of it is there on
    Windows."""
    return sys.platform == "win32"


def system() -> str:
    """Where this runs, in words: Termux, Linux or Windows."""
    if not on_pc():
        return "Termux"
    return "Windows" if on_windows() else "Linux"


def user_home() -> str:
    """The home holding ~/.android's keys and ~/.gradle: Termux's on the
    phone (also seen from the container), the PC's own there."""
    return str(Path.home()) if on_pc() else TERMUX_HOME


def load_pc_environment() -> None:
    """On the PC, PC_ENVIRONMENT's variables where the environment lacks
    them, and the SDK's build-tools (apksigner) on PATH."""
    if not on_pc():
        return
    try:
        lines = PC_ENVIRONMENT.read_text(encoding="utf-8").splitlines()
    except OSError:
        lines = []
    for line in lines:
        line = line.strip()
        if line and not line.startswith("#") and "=" in line:
            name, value = line.split("=", 1)
            os.environ.setdefault(name.strip(),
                                  os.path.expandvars(value.strip()))
    sdk = os.environ.get("ANDROID_HOME")
    if sdk:
        tools = Path(sdk, "build-tools", PC_BUILD_TOOLS)
        os.environ["PATH"] = os.pathsep.join(
            [str(tools), str(Path(sdk, "platform-tools")),
             os.environ.get("PATH", "")])


def maestro_step(*args: str, terminal: bool = False) -> None:
    """A step that is maestro's C++ now (`maestro step <name> <args…>`):
    maestro handed its own path over (MAESTRO_BIN), and the step prints
    itself, its output streamed to the run's log as any other. terminal:
    on this terminal instead (the front's adb prompt)."""
    maestro = os.environ.get("MAESTRO_BIN")
    if not maestro:
        raise Failure(f"the step {args[0]} is maestro's C++ now: run the "
                      "build from maestro (no MAESTRO_BIN here)")
    command = [maestro, "step", *args]
    code = (subprocess.run(command, check=False).returncode if terminal
            else stream(command)[0])
    if code != 0:
        raise Failure(f"maestro step {' '.join(args)} failed (see above)")


def native_python() -> str:
    """The Python of py/'s environment (uv's, Python 3.15): this one,
    natively and on the PC alike. Never Termux's system Python."""
    return sys.executable


def worker_command() -> list[str]:
    """How the worker runs: this same environment's Python on the steps
    package (maestro runs everything natively, so it is already there)."""
    return [sys.executable, str(MAIN)]


def native(*args: str) -> list[str]:
    """A command for native Termux (as it is, when already there or on
    the PC)."""
    if running_natively() or on_pc():
        return list(args)
    return ["native", *args]


def termux(*args: str) -> list[str]:
    """A native command with Termux's PATH (on the PC, the PC's: through
    env all the same, since callers put NAME=value first)."""
    if on_pc():
        return ["env", *args]
    return native("env", TERMUX_PATH, *args)


def available_mb() -> int:
    """MemAvailable from /proc/meminfo, in MB (0 if unreadable)."""
    try:
        for line in Path("/proc/meminfo").read_text().splitlines():
            if line.startswith("MemAvailable:"):
                return int(line.split()[1]) // 1024
    except OSError:
        pass
    return 0


def build_jobs() -> int:
    """Compile jobs for the free memory: Ninja's default of ten let Android's
    low-memory killer take Termux down mid-build (2026-10-16). On the PC,
    one per thread."""
    if on_pc():
        return os.cpu_count() or MAX_JOBS
    return max(MIN_JOBS, min(MAX_JOBS, available_mb() // JOB_MEMORY_MB))
