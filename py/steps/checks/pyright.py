"""pyright on the project's Python, before the worker starts."""

from __future__ import annotations

import argparse
import shutil
from pathlib import Path

from ..common import Failure, step, stream
from .options import CheckOptions


class PyrightCheck:
    """pyright in strict mode (pyrightconfig.json: typeCheckingMode strict,
    2026-10-25, the user's request) on the project's Python, buildApk.py and
    cmake/*.py; a finding stops the run before the worker starts. The
    front's step, since pyright is the container's (Termux has none): a run
    started natively notes that and goes on."""

    def __init__(self, args: argparse.Namespace) -> None:
        self.args = args

    def wanted(self) -> bool:
        options = CheckOptions(self.args)
        return (options.on and not self.args.unfreeze and options.python and
                Path("pyrightconfig.json").exists())

    def run(self) -> None:
        if not self.wanted():
            return
        if shutil.which("pyright") is None:
            print("\n(pyright: none on this side; a run started in the "
                  "container, or where pyright is installed, checks the "
                  "Python)")
            return
        with step("pyright (strict)"):
            if stream(["pyright"])[0] != 0:
                raise Failure("pyright found something (above): fix it, or "
                              "build without --check")
