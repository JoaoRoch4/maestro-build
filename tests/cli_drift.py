"""The C++ option table against buildapk/cli.py's parser.

Run by ctest from the app's root: python3 maestro/tests/cli_drift.py
<maestro binary>. The binary lists its table with --list-options;
an option added to (or changed in) cli.py fails here until the table has it.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys

# The app's root (ctest's working dir), where buildapk/ is: Python puts the
# script's own folder on the path, not the current one.
sys.path.insert(0, os.getcwd())

from buildapk.cli import make_parser  # noqa: E402


def from_python() -> list[tuple[str, str, str, int, str, int]]:
    """cli.py's options, in the order argparse registers them."""
    rows: list[tuple[str, str, str, int, str, int]] = []
    for action in make_parser()._actions:  # pyright: ignore[reportPrivateUsage]
        letters = [s[1:] for s in action.option_strings
                   if not s.startswith("--")]
        names = [s[2:] for s in action.option_strings if s.startswith("--")]
        metavar = action.metavar if isinstance(action.metavar, str) else ""
        if action.nargs != 0 and not metavar:
            metavar = names[0].upper()
        takes_value = 0 if action.nargs == 0 else 1
        rows.append((letters[0] if letters else "", names[0],
                     names[1] if len(names) > 1 else "", takes_value,
                     metavar if takes_value else "",
                     1 if action.help == argparse.SUPPRESS else 0))
    return rows


def from_cpp(binary: str) -> list[tuple[str, str, str, int, str, int]]:
    out = subprocess.run([binary, "--list-options"], check=True,
                         capture_output=True, text=True).stdout
    rows: list[tuple[str, str, str, int, str, int]] = []
    for line in out.splitlines():
        letter, name, alias, takes_value, metavar, hidden = line.split("\t")
        rows.append((letter, name, alias, int(takes_value), metavar,
                     int(hidden)))
    return rows


def main() -> int:
    python = from_python()
    cpp = from_cpp(sys.argv[1])
    # The hidden ones keep no metavar in the table (no menu, no help line).
    cpp = [row if not row[5] else (*row[:4], python_metavar(python, row[1]),
                                   row[5]) for row in cpp]
    if python == cpp:
        print(f"{len(cpp)} options, the same as cli.py's")
        return 0
    print("the option table differs from buildapk/cli.py's:")
    for row in python:
        if row not in cpp:
            print(f"  cli.py only:  {row}")
    for row in cpp:
        if row not in python:
            print(f"  C++ only:     {row}")
    if sorted(python) == sorted(cpp):
        print("  (the same options, in another order)")
    return 1


def python_metavar(rows: list[tuple[str, str, str, int, str, int]],
                   name: str) -> str:
    return next((row[4] for row in rows if row[1] == name), "")


if __name__ == "__main__":
    sys.exit(main())
