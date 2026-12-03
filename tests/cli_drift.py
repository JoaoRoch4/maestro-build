"""maestro's build options against maestro/py's parser (steps/cli.py).

Run by ctest on the steps' own Python 3.15, through uv (CMakeLists.txt), with
the maestro binary as its argument. maestro has its own grammar (the user,
2026-12-01: "toda a estrutura de args do buildApk.py vai ser refeita"), but
maestro/py's steps still run what isn't in C++ yet, with the --long options
maestro gives them. So:

- every option of maestro's (--list-options) that isn't its own exists in
  steps/cli.py under the same long name, taking a value as there;
- what maestro gives the steps for a few lines (--steps-args) parses with
  steps/cli.py's make_parser();
- the words the steps still run (tail, stop, unfreeze) have their options
  there.

A bridge test: it goes with maestro/py.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

# maestro/py, where the steps are: Python puts the script's own folder
# (maestro/tests) on the path, not that one.
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "py"))

from steps.cli import make_parser  # noqa: E402

# Lines the build takes, each given to the steps as --steps-args says.
LINES: list[list[str]] = [
    ["-xlT"],
    ["-tDj", "2"],
    ["-AOg"],
    ["max", "only", "x", "only", "y", "check"],
    ["-P", "5555", "-nrB"],
    ["-gX", "-L", "a.log", "-v"],
    ["-kN", "ast", "ir", "asm", "doc"],
    ["-cfbwM", "preview"],
]

# The words maestro still runs through the steps.
WORDS = ["--tail", "--stop", "--unfreeze"]


def python_options() -> dict[str, bool]:
    """steps/cli.py's long names, and whether each takes a value."""
    options: dict[str, bool] = {}
    for action in make_parser()._actions:  # pyright: ignore[reportPrivateUsage]
        for name in action.option_strings:
            if name.startswith("--"):
                options[name[2:]] = action.nargs != 0
    return options


def maestro_options(binary: str) -> list[tuple[str, bool]]:
    """maestro's options that aren't its own: name and takes a value."""
    out = subprocess.run([binary, "--list-options"], check=True,
                         capture_output=True, text=True).stdout
    rows: list[tuple[str, bool]] = []
    for line in out.splitlines():
        _letter, name, _alias, takes_value, _metavar, own = line.split("\t")
        if own == "0":
            rows.append((name, takes_value == "1"))
    return rows


def steps_args(binary: str, line: list[str]) -> list[str]:
    out = subprocess.run([binary, "--steps-args", *line], check=True,
                         capture_output=True, text=True).stdout
    return out.splitlines()


def refused(args: list[str]) -> str | None:
    """Why steps/cli.py's parser refuses args, or None when it takes them."""
    parser = make_parser()
    parser.exit_on_error = False
    try:
        parser.parse_args(args)
    except argparse.ArgumentError as error:
        return str(error)
    except SystemExit:  # What exit_on_error doesn't cover (unknown ones).
        return "argparse exited"
    return None


def main() -> int:
    binary = sys.argv[1]
    python = python_options()
    options = maestro_options(binary)
    problems: list[str] = []
    for name, takes_value in options:
        if name not in python:
            problems.append(f"--{name}: not in steps/cli.py")
        elif python[name] != takes_value:
            problems.append(f"--{name}: takes a value in one, not the other")
    for word in WORDS:
        if word[2:] not in python:
            problems.append(f"{word}: maestro's word, not in steps/cli.py")
    for line in LINES:
        args = steps_args(binary, line)
        if (why := refused(args)) is not None:
            problems.append(f"{line} -> {args}: steps/cli.py refuses it "
                            f"({why})")
    if problems:
        print("maestro and maestro/py/steps/cli.py differ:")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print(f"{len(options)} options and {len(LINES)} lines maestro/py's "
          "steps take")
    return 0


if __name__ == "__main__":
    sys.exit(main())
