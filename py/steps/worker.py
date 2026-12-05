"""The worker: the run itself, in native Termux, writing only its log."""

from __future__ import annotations

import argparse
import os
import signal
import sys
import time
from pathlib import Path

from .boost import Boost
from .checks import CheckOptions
from .common import JDK, PREFIX, TERMUX_HOME, Failure, maestro_step, on_pc
from .gradle import INFO_GRADLE, VERBOSE_GRADLE, Gradle
from .runlog import RunLog
from .stamped import Stamped, clock, length
from .targets import PREVIEW_LOG, TERMUX_LOG, Target
from .variant import choose


def detach_from_terminal() -> None:
    """The worker off the terminal of `native`'s tmux pane: its stdin,
    stdout and stderr to /dev/null (it writes to the run's log alone) and a
    session of its own. In a process group of its own on that terminal it
    was a background job of it, and the first child that touched it (rish,
    2026-10-25) was stopped for good by SIGTTIN; the run stood still for 24
    minutes. Still its own process group: a SIGTERM to it stops ninja and the
    compilers too.

    Started by a front in Termux (Popen's start_new_session) it already
    leads a session of its own, where setsid() and setpgrp() both fail with
    EPERM: until 2026-10-25 that OSError ended every run started natively
    before it wrote a line."""
    devnull = os.open(os.devnull, os.O_RDWR)
    for fd in (0, 1, 2):
        os.dup2(devnull, fd)
    os.close(devnull)
    if os.getsid(0) == os.getpid():
        return  # Its own session and group already.
    try:
        os.setsid()
    except OSError:  # A group leader: off the terminal's stdio anyway.
        try:
            os.setpgrp()
        except OSError:
            pass


class Worker:
    """The run in native Termux (buildApk.py … --native-rerun --run-log
    <log>): the boost, the build's steps, the checks when asked, then the
    install. Its log is the run's; the front follows it."""

    def __init__(self, args: argparse.Namespace, targets: list[Target],
                 run_log: Path) -> None:
        self.args = args
        # One, or with --all the app's and the debuggable APK's.
        self.targets = targets
        self.target = targets[0]
        self.run_log = run_log
        self.pid_file = run_log.with_suffix(".pid")
        # Gradle's daemons stopped for the checks already, in this run.
        self.gradle_stopped = False

    @staticmethod
    def interrupted(_signum: int, _frame: object) -> None:
        """A SIGTERM to the worker: out through the steps' cleanup
        (unboost)."""
        raise KeyboardInterrupt

    def environment(self) -> None:
        """Termux's PATH, rish, and the JDK Gradle runs on (on the PC,
        its own: load_pc_environment() did the rest)."""
        # Gradle at info level always: its whole output goes to the APK
        # step's own log (ApkOutput), the screen shows its gist.
        os.environ["GRADLE_OPTS"] = " ".join(
            [os.environ.get("GRADLE_OPTS", ""),
             *(VERBOSE_GRADLE if self.args.verbose else INFO_GRADLE)]).strip()
        if on_pc():
            return
        # A job started by `native` has the container's PATH, which natively
        # misses Termux's own folders.
        os.environ["PATH"] = os.pathsep.join(
            [f"{TERMUX_HOME}/.local/bin", f"{TERMUX_HOME}/rish",
             f"{PREFIX}/bin", "/system/bin", os.environ.get("PATH", "")])
        os.environ.setdefault("RISH_APPLICATION_ID", "com.termux")
        if (JDK / "bin/java").exists():
            os.environ["JAVA_HOME"] = str(JDK)
            os.environ["PATH"] = f"{JDK}/bin{os.pathsep}{os.environ['PATH']}"
        else:
            print(f"maestro: no {JDK} (pkg install openjdk-25): Gradle runs "
                  "on Termux's default java", file=sys.stderr)

    def run(self) -> int:
        """The worker's run; its exit code."""
        # Its own process group, so stopping it stops ninja and the
        # compilers too, and a SIGTERM still undoes the boost on the way out.
        detach_from_terminal()
        signal.signal(signal.SIGTERM, self.interrupted)
        self.environment()
        self.pid_file.write_text(f"{os.getpid()}\n")
        start = time.monotonic()
        try:
            self.steps()
        except Failure as failure:
            print(f"\nmaestro: {failure}", file=sys.stderr)
            return 1
        except KeyboardInterrupt:
            print("\nmaestro: interrupted", file=sys.stderr)
            return 130
        finally:
            self.stop_daemons()
            self.pid_file.unlink(missing_ok=True)
        began = Stamped.start_of(self.run_log)
        ended = time.time()
        print(f"\nDone in {length(ended - began)} ({clock(began)} → "
              f"{clock(ended)}; this worker {time.monotonic() - start:.0f} s).")
        return 0

    def stop_daemons(self) -> None:
        """Gradle's daemons and Kotlin's compile daemons a build here may
        have started, stopped at its end whatever the end (the user's request
        of 2026-11-25): idle, they kept their heaps for their timeouts, and
        Android's lmkd takes Termux down when memory runs out. Once: gradlew
        --stop stops every daemon of that Gradle. Nothing for a cloud run."""
        if self.args.cloud or self.args.unfreeze:
            return
        gradle = next((t for t in self.targets if t.uses_gradle), None)
        if gradle is None:
            return
        Gradle(gradle).stop()
        Gradle.stop_kotlin()

    def steps(self) -> None:
        """What the arguments ask, in order."""
        args, target = self.args, self.target
        if args.unfreeze:
            Boost.restore_leftover()
            return
        if args.cloud:
            # Built and downloaded by the front (`maestro step cloud`).
            for each in self.targets:
                wanted = (each.build_dir / "MediaPlayerApp" if each.is_termux
                          else each.unsigned_apk)
                if not wanted.exists():
                    raise Failure(f"no cloud build ({wanted}): the front "
                                  "downloads it (maestro -g, not the worker "
                                  "alone)")
            if args.termux:
                self.open_termux()
            else:
                self.install_all()
            return
        # The battery and the boost are the phone's, when it builds.
        phone_builds = not on_pc()
        if phone_builds:
            maestro_step("battery", *(["--force"] if args.force else []))
        if phone_builds and args.free_memory:
            maestro_step("free-memory",
                         *(["--browsers-on"] if args.browsers_on else []))
        boost = phone_builds and not args.no_boost
        if args.check_only:
            # Boosted too: the checks compile every file again.
            with Boost(boost, args.browsers_on):
                self.lint()
            return
        # One cycle (the user's request of 2026-11-25: -A doesn't repeat it):
        # every build, then every check (Gradle's daemons stopped once), and
        # with --all the installs too, the boost held throughout and undone
        # at the very end; the daemons go after it (run()'s finally). One
        # APK opens once installed: unboosted before, or a frozen app
        # wouldn't open.
        installs_inside = args.all and not args.termux
        with Boost(boost, args.browsers_on):
            for each in self.targets:
                self.build(each)
            for each in self.targets:
                self.lint(each)
            if installs_inside:
                self.install_all()
        if args.termux:
            self.open_termux()
        elif not installs_inside:
            self.install_all()

    def open_termux(self) -> None:
        """The Termux build opened on Termux:X11, unless --no-run or --all
        (which makes them all and opens none)."""
        args = self.args
        if args.no_run or args.all:
            return
        maestro_step("x11", self.target.preset,
                     *(["--preview"] if args.preview else []))
        if args.log and not args.native_rerun:
            RunLog.follow(PREVIEW_LOG if args.preview else TERMUX_LOG)

    def build(self, target: Target) -> None:
        """One target's build steps (its checks come after every build:
        steps()): clean, vcpkg, configure, java, the build and with
        --verbose the Maven tree, all maestro's C++ since 2026-12-05
        (src/cmakestep.cpp, `maestro step target`)."""
        args = self.args
        maestro_step("target", target.preset,
                     *(["--clean"] if args.clean else []),
                     *(["--jobs", str(args.jobs)] if args.jobs else []),
                     *(["--verbose"] if args.verbose else []))

    def lint(self, target: Target | None = None) -> None:
        """The checks and outputs asked, with the memory Gradle's idle
        daemon held."""
        target = target or self.target
        if (target.uses_gradle and CheckOptions(self.args).on and
                not self.gradle_stopped):
            Gradle(target).stop()
            self.gradle_stopped = True
        # qmllint, the C++ checks and outputs, Doxygen: src/lintstep.cpp.
        args, options = self.args, CheckOptions(self.args)
        if not (options.on or options.outputs or args.doc):
            return
        maestro_step("lint", target.preset,
                     *(["--check"] if options.on else []),
                     *(["--qml"] if options.qml else []),
                     *(f"--{kind}" for kind in options.outputs),
                     *(["--doc"] if args.doc else []),
                     *(word for text in (args.only or [])
                       for word in ("--only", text)),
                     *(["--only-checks"] if args.check_only else []),
                     *(["--jobs", str(args.jobs)] if args.jobs else []))

    def install_all(self) -> None:
        """Every target's APK signed, then installed; opened only when the
        run makes one (--all opens none)."""
        for target in self.targets:
            choose(target.variant)
            self.install_and_open(target, open_it=not self.args.all)

    def install_and_open(self, target: Target, open_it: bool) -> None:
        """The APK's steps after the build: sign, install, open, log."""
        args = self.args
        maestro_step("sign", target.preset)  # src/signstep.cpp
        if args.no_install:
            return
        # adb or rish, install, open and the log: src/phone.cpp. The front
        # follows the log once the worker is over (see Front), so not in the
        # native re-run.
        follow = args.log and not args.native_rerun
        try:
            maestro_step("install", target.preset,
                         *(["--port", args.port] if args.port else []),
                         *(["--no-prompt"] if args.native_rerun else []),
                         *(["--open"] if open_it and not args.no_run
                           else []),
                         *(["--log"] if follow else []))
        except KeyboardInterrupt:
            if not follow:
                raise
            print()  # Ctrl+C ends the log, as it always did.
