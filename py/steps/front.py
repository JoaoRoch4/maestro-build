"""The front: the run as the user started it, in the container or in Termux."""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

from .checks import CheckOptions
from .common import (
    Failure, maestro_step, native, on_pc, running_natively, system,
    worker_command,
)
from .linecolor import LineColor
from .runlog import RunLog
from .stop import RunStopper
from .targets import PREVIEW_LOG, TERMUX_LOG, Target


class Front:
    """The parts that need this terminal (the adb port prompt) or the
    container (pyright, gh for --cloud), then the worker, in native Termux
    and a session of its own, writing only to the run's log, which this
    terminal follows (tail -F) until the worker ends. Ctrl+C stops the run;
    a second one, or --background, leaves it going."""

    STOP_HINT = "maestro stop stops it"

    def __init__(self, args: argparse.Namespace,
                 targets: list[Target]) -> None:
        self.args = args
        self.targets = targets
        self.target = targets[0]
        self.connected = False  # adb, before the worker.

    def launch(self) -> int:
        """The run; its exit code (the worker's, when it was followed)."""
        args = self.args
        if (not running_natively() and not on_pc() and
                shutil.which("native") is None):
            print("maestro: `native` is not on PATH (see ~/native-run)",
                  file=sys.stderr)
            return 1
        run_log = RunLog.start(self.target, Path(args.log_file)
                               if args.log_file else None)
        print(f"log: {run_log} (on {system()})")
        try:
            self.prepare()
        except Failure as failure:
            print(f"\nmaestro: {failure}", file=sys.stderr)
            return 1
        RunLog.stop()
        offset = run_log.stat().st_size
        # The whole run in native Termux: no proot under Python, no `native`
        # round trip per command.
        worker = subprocess.Popen(
            native(*worker_command(), *sys.argv[1:], "--native-rerun",
                   "--run-log", str(run_log)),
            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, start_new_session=True)
        if args.background:
            print(f"running in the background: maestro tail follows it; "
                  f"{self.STOP_HINT}")
            return 0
        code = self.follow(worker, run_log, offset)
        if code is None:
            return 130
        if code != 0 and run_log.stat().st_size <= offset:
            print(f"\nmaestro: the worker ended with code {code} before "
                  f"writing a line (run it by hand to see why: "
                  f"{' '.join(worker_command())} {' '.join(sys.argv[1:])} "
                  "--native-rerun)", file=sys.stderr)
        if code == 0 and args.log and not args.no_run:
            try:
                self.follow_app()
            except Failure as failure:
                print(f"\nmaestro: {failure}", file=sys.stderr)
                return 1
        return code

    def prepare(self) -> None:
        """What must happen here before the worker: pyright (the
        container's), the cloud's build (gh), and adb (its port prompt
        needs this terminal)."""
        args = self.args
        # pyright (strict) on the project's Python: src/lintstep.cpp.
        if (CheckOptions(args).on and not args.unfreeze and
                CheckOptions(args).python):
            maestro_step("pyright")
        # gh on either side: Termux has its own since 2026-11-25.
        if args.cloud:
            # Found or started, watched, logged, downloaded:
            # src/cloudstep.cpp.
            maestro_step("cloud", *(f"{target.preset}:{target.cloud}"
                                    for target in self.targets))
        if not (args.termux or args.no_install or args.unfreeze or
                args.check_only):
            # adb connected here, where its port prompt has a terminal
            # (src/phone.cpp); the worker finds the connection.
            try:
                maestro_step("install", self.targets[0].preset,
                             "--connect-only",
                             *(["--port", args.port] if args.port else []),
                             terminal=True)
                self.connected = True
            except Failure:
                self.connected = False

    def follow(self, worker: subprocess.Popen[bytes], run_log: Path,
               offset: int) -> int | None:
        """The run's log from offset until the worker ends; its exit code,
        or None when a second Ctrl+C left it going."""
        # Not tail --pid: an exited worker stays a zombie until wait() reaps
        # it, and tail would take it for alive while this waited on tail.
        colored = LineColor.wanted(sys.stdout)
        tail = subprocess.Popen(["tail", "-c", f"+{offset + 1}", "-F",
                                 str(run_log)],
                                stdout=subprocess.PIPE if colored else None,
                                text=True, errors="replace")
        painter: threading.Thread | None = None
        if colored:
            painter = threading.Thread(target=self.paint, args=(tail,),
                                       daemon=True)
            painter.start()
        try:
            try:
                code = worker.wait()
            except KeyboardInterrupt:
                # Ctrl+C stops the run (2026-10-25, the user: "não consegui
                # cancelar"; it only stopped the following until then), and
                # this follows it to its end: the boost undone,
                # "interrupted".
                print("\nmaestro: stopping the run (Ctrl+C again leaves it "
                      "running)", file=sys.stderr, flush=True)
                RunStopper.stop(run_log)
                code = worker.wait()
            time.sleep(1.5)  # tail -F looks once a second: its last lines.
        except KeyboardInterrupt:
            tail.terminate()
            print(f"\nmaestro: the run goes on in the background: "
                  f"maestro tail follows it again; {self.STOP_HINT}",
                  file=sys.stderr)
            return None
        tail.terminate()
        tail.wait()
        if painter is not None:
            painter.join(timeout=2)
        return code

    @staticmethod
    def paint(tail: subprocess.Popen[str]) -> None:
        """tail's lines on this terminal, colored (LineColor)."""
        assert tail.stdout is not None
        colors = LineColor()
        for line in tail.stdout:
            sys.stdout.write(colors.paint(line))
            sys.stdout.flush()

    def follow_app(self) -> None:
        """--log: the app's log, after a worker that succeeded."""
        if self.args.termux:
            RunLog.follow(PREVIEW_LOG if self.args.preview else TERMUX_LOG)
        elif self.connected:
            try:
                maestro_step("install", self.targets[0].preset, "--log-only",
                             terminal=True)
            except KeyboardInterrupt:
                print()
            except Failure as failure:
                print(f"maestro: {failure}", file=sys.stderr)
        else:
            print("maestro: --log needs adb", file=sys.stderr)
