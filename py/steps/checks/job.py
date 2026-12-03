"""One check or output for one file, and the compile command it reuses."""

from __future__ import annotations

import os
import shlex
from dataclasses import dataclass

# The readable outputs, by kind, with their file's extension in
# <build>/lint/<kind>/.
OUTPUTS = {"ast": ".txt", "ir": ".ll", "asm": ".s"}


LAUNCHERS = {"ccache", "sccache"}


# Flags that take the next argument and only matter to the object file.
WITH_VALUE = {"-o", "-MT", "-MF", "-MQ"}


ALONE = {"-c", "-MD", "-MMD"}


@dataclass(frozen=True)
class Job:
    """One check or output for one file."""

    kind: str  # clangd, clang-tidy, clang-check, ast, ir or asm.
    path: str
    command: list[str]
    cwd: str | None  # None: a scratch dir (the analyzer leaves files).
    output: str | None  # The file its stdout goes to (ast, ir, asm).


class CompileCommand:
    """A compile database entry's command, as the outputs reuse it."""

    def __init__(self, entry: dict[str, str]) -> None:
        args = (entry["arguments"] if "arguments" in entry
                else shlex.split(entry["command"]))
        if os.path.basename(args[0]) in LAUNCHERS:  # ccache
            args = args[1:]
        self.args: list[str] = list(args)

    def without_output(self) -> list[str]:
        """The command less -c, -o <object> and the dependency file flags."""
        kept: list[str] = []
        skip = False
        for arg in self.args:
            if skip:
                skip = False
            elif arg in WITH_VALUE:
                skip = True
            elif arg not in ALONE:
                kept.append(arg)
        return kept
