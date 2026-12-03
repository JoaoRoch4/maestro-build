"""The project maestro builds, for the tests that read its files (its
CMakeLists.txt, presets and workflows): found as maestro finds it, never a
path written here.

maestro (src/session.cpp, src/project.h) takes $MAESTRO_PROJECT first, and
else the project its maestro.yaml names, the one `maestro change proj -C
<folder>` last set. With neither, project_root() skips the test that asks.
"""

from __future__ import annotations

import os
import re
import unittest
from pathlib import Path

from steps.common import TERMUX_HOME

# maestro.yaml's own `project:` line (the one at the top level, not
# last.project), its value bare or quoted.
PROJECT_LINE = re.compile(r"^project:[ \t]*(.*?)[ \t]*$", re.MULTILINE)

NONE_NAMED = ("no project to read: set MAESTRO_PROJECT, or point maestro "
              "at one with `maestro change proj -C <folder>`")


def config_files() -> list[Path]:
    """maestro.yaml where maestro looks for it (config_file(): under
    $XDG_CONFIG_HOME, else $HOME/.config), then Termux's home's, the one of
    the maestro that builds when these tests run in the proot."""
    files: list[Path] = []
    xdg = os.environ.get("XDG_CONFIG_HOME", "")
    home = os.environ.get("HOME", "")
    if xdg:
        files.append(Path(xdg, "maestro", "maestro.yaml"))
    elif home:
        files.append(Path(home, ".config", "maestro", "maestro.yaml"))
    files.append(Path(TERMUX_HOME, ".config", "maestro", "maestro.yaml"))
    return files


def configured() -> Path | None:
    """The project the first maestro.yaml that names one names, while that
    folder exists (a project gone is no project: maestro refuses it too)."""
    for file in config_files():
        try:
            text = file.read_text()
        except OSError:
            continue
        match = PROJECT_LINE.search(text)
        value = match.group(1).strip("\"'") if match else ""
        if value:
            return Path(value) if Path(value).is_dir() else None
    return None


def named(text: str, current: Path | None) -> Path:
    """$MAESTRO_PROJECT as resolve_project() reads it: a path (a leading ~
    is home, a relative one starts at cwd), or, when no such folder exists
    and the text is a bare name, the folder of that name beside the current
    project."""
    path = Path(text).expanduser()
    if (not path.is_dir() and current is not None
            and len(Path(text).parts) == 1):
        return current.parent / text
    return path


def find() -> Path | None:
    """The project's root, or None when nothing names one."""
    current = configured()
    text = os.environ.get("MAESTRO_PROJECT", "")
    return named(text, current) if text else current


ROOT = find()


def project_root() -> Path:
    """The project's root, or the test skipped when nothing names one."""
    if ROOT is None:
        raise unittest.SkipTest(NONE_NAMED)
    return ROOT
