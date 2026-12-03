"""maestro's steps not in C++ yet, run from the project's root.

maestro (src/steps.cpp) runs `env -C <project> uv run --project
<maestro-build>/py python <maestro-build>/py/main.py <--long options>`: in
the project's root, from maestro's own folder, on this uv project's own
Python 3.15: never ./buildApk.py nor the system Python (the
user, 2026-12-01). As a script, its folder is on sys.path, so `steps`
imports from wherever it runs.
"""

from __future__ import annotations

import sys
from pathlib import Path

from steps.runner import main

if __name__ == "__main__":
    sys.exit(main(Path.cwd()))
