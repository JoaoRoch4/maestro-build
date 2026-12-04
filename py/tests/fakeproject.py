"""A project of the app's packages alone, for the tests that ask a variant
its package: the steps read the packages from the cwd's project
(steps/packages.py), and the tests run where there is none (in py/, and in
the cloud with no project checked out).
"""

from __future__ import annotations

import os
import tempfile
from collections.abc import Generator
from contextlib import contextmanager
from pathlib import Path

from steps.packages import packages_at

# OwlView's (its src/core/addresses.h), which the tests' expectations name.
APP = "com.rocha.owlview"
CLASSES = "com.example.qtmediaplayer"
HEADER = (f'#define OWL_APP_ID "{APP}"\n'
          f'#define OWL_JAVA_PACKAGE "{CLASSES}"\n')


def write(root: Path, files: dict[str, str]) -> None:
    """Writes files (a path under root, then its text)."""
    for name, text in files.items():
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)


@contextmanager
def fake_project(files: dict[str, str] | None = None) -> Generator[Path]:
    """A temporary project, the cwd while the block runs: files, or a
    src/core/addresses.h with APP and CLASSES. packages()'s cache is emptied
    on the way in and out, so no other project's packages linger."""
    cwd = os.getcwd()
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        write(root, files if files is not None
              else {"src/core/addresses.h": HEADER})
        packages_at.cache_clear()
        os.chdir(root)
        try:
            yield root
        finally:
            os.chdir(cwd)
            packages_at.cache_clear()
