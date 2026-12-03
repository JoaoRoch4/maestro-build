"""The step lint: the checks and outputs on the build just made."""

from __future__ import annotations

import argparse
from pathlib import Path

from ..common import Failure, step, stream
from ..targets import Target
from .cpp import CppChecks, check_jobs
from .options import CheckOptions
from .qmllint import QmlLint


class Lint:
    """The checks on the build just made: qmllint, then the C++ ones; a
    finding stops the run before anything is installed. --ast, --ir, --asm
    and --doc go along."""

    def __init__(self, args: argparse.Namespace, target: Target) -> None:
        self.args = args
        self.target = target
        self.options = CheckOptions(args)

    def run(self) -> None:
        args, target = self.args, self.target
        check = self.options.on
        outputs = self.options.outputs
        if not check and not outputs and not args.doc:
            return
        if not (target.build_dir / "compile_commands.json").exists():
            raise Failure(f"no {target.build_dir}/compile_commands.json: "
                          "build it first (without --check-only)")
        failed: list[str] = []
        # A project with QML has its lint settings at the root (.qmllint.ini).
        if check and Path(".qmllint.ini").exists() and self.options.qml:
            with step("qmllint"):
                if not QmlLint(target).run():
                    failed.append("qmllint")
        if check or outputs:
            with step("C++ checks" if check else "C++ outputs"):
                checks = CppChecks(target.build_dir, check, outputs,
                                   args.only, args.check_only)
                if checks.run(args.jobs or check_jobs()):
                    failed.append("the C++ checks")
        if args.doc:
            with step("doc (Doxygen)"):
                out = (target.build_dir / "doc").resolve()
                out.mkdir(parents=True, exist_ok=True)
                if stream(["env", f"DOC_OUT={out}", "doxygen", "Doxyfile"])[0]:
                    failed.append("Doxygen")
                print(f"    {out}/html/index.html")
        if failed:
            raise Failure(f"{' and '.join(failed)} found something (above): "
                          "fix it, or build without --check")
