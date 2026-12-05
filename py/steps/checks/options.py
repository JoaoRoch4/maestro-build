"""What the command line asks of the checks."""

from __future__ import annotations

import argparse

# The readable outputs, in order (their files: src/cppchecks.h).
OUTPUTS = ("ast", "ir", "asm")

CHECK_JOBS = 3  # Files at once at most (--jobs sets it; src/cppchecks.h).


class CheckOptions:
    """The checks and outputs a run asks for, from its arguments."""

    def __init__(self, args: argparse.Namespace) -> None:
        self.args = args

    @property
    def on(self) -> bool:
        """Whether the checks run: asked for (--check, or --check-only), and
        not turned off (--no-check, for --check-only's outputs alone)."""
        return bool((self.args.check or self.args.check_only) and
                    not self.args.no_check)

    @property
    def outputs(self) -> list[str]:
        """The readable outputs asked (--ast, --ir, --asm), in order."""
        return [kind for kind in OUTPUTS if getattr(self.args, kind)]

    def _named(self, extension: str) -> bool:
        """Unless --check-only --only names no file of this extension."""
        args = self.args
        return not (args.check_only and args.only and
                    not any(extension in text for text in args.only))

    @property
    def python(self) -> bool:
        """pyright runs unless --check-only --only names no .py file."""
        return self._named(".py")

    @property
    def qml(self) -> bool:
        """qmllint runs unless --check-only --only names no .qml file."""
        return self._named(".qml")
