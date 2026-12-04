"""The app's two packages, read from the project maestro builds (the user's
request of 2026-12-03, "faz o maestro ler os pacotes do addresses.h"), never
written here:

- the installed app's id: OWL_APP_ID of src/core/addresses.h; in a project
  without it (OwlView before 2026-12-03), the applicationId of its Gradle
  file; when that sets none (the legacy branch), the classes' package,
  which Gradle then takes as the id too;
- the Kotlin classes' package, Gradle's namespace, which `am start -n` and
  the JNI names follow: OWL_JAVA_PACKAGE of the header; without it, the
  QT_ANDROID_PACKAGE_NAME of CMakeLists.txt.

The steps run in the project's root (runner.main), so packages() reads the
cwd's, once per root. What can't be read fails the step that asks, naming
the files: no package written here hides a project that changed.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from functools import cache
from pathlib import Path

from .common import Failure

HEADER = Path("src/core/addresses.h")
CMAKE = Path("CMakeLists.txt")
# Kotlin's since OwlView 0.0.1; Groovy's on the legacy branch.
GRADLE_FILES = (Path("android/build.gradle.kts"), Path("android/build.gradle"))

# A definition clang-format broke after its name is one line again, as
# cmake/addresses.cmake joins it.
CONTINUATION = re.compile(r"\\\n[ \t]*")
# Gradle's applicationId: a string, or flavour.getProperty("appId", "…")'s
# default (OwlView from 0.0.1 until 2026-12-03).
APPLICATION_ID = re.compile(
    r"""\bapplicationId\b\s*=?\s*"""
    r"""(?:flavour\.getProperty\(\s*["']appId["']\s*,\s*)?["']([\w.]+)["']""")
ANY_APPLICATION_ID = re.compile(r"\bapplicationId\b")
PACKAGE_NAME = re.compile(r'\bQT_ANDROID_PACKAGE_NAME\s+"([\w.]+)"')


def macro(header: str, name: str) -> str | None:
    """The text of the header's one-line `#define <name> "text"`, the only
    form cmake/addresses.cmake reads; None without one."""
    found = re.search(rf'^#define {re.escape(name)} "([^"\\]*)"$',
                      CONTINUATION.sub("", header), re.MULTILINE)
    return found.group(1) if found else None


def read(file: Path) -> str:
    """The file's text, empty when it isn't there."""
    try:
        return file.read_text()
    except OSError:
        return ""


@dataclass(frozen=True)
class Packages:
    """The installed app's id (the release APK's; the debuggable ones add
    their suffix) and its Kotlin classes' package."""

    app: str
    classes: str

    @staticmethod
    def of(root: Path) -> Packages:
        """The project's at root, as the module's docstring says."""
        header = read(root / HEADER)
        cmake = PACKAGE_NAME.search(read(root / CMAKE))
        classes = (macro(header, "OWL_JAVA_PACKAGE") or
                   (cmake.group(1) if cmake else None))
        if not classes:
            raise Failure(
                f"{root}: no package for the app's classes: neither "
                f'`#define OWL_JAVA_PACKAGE "<package>"` in {HEADER} nor '
                f'QT_ANDROID_PACKAGE_NAME "<package>" in {CMAKE}')
        app = macro(header, "OWL_APP_ID")
        if app:
            return Packages(app, classes)
        gradle = next((text for text in
                       (read(root / file) for file in GRADLE_FILES) if text),
                      "")
        found = APPLICATION_ID.search(gradle)
        if found:
            return Packages(found.group(1), classes)
        if ANY_APPLICATION_ID.search(gradle):
            raise Failure(
                f"{root}: no OWL_APP_ID in {HEADER}, and the Gradle file's "
                "applicationId is no plain string to read")
        return Packages(classes, classes)


@cache
def packages_at(root: Path) -> Packages:
    """Packages.of(root), read once."""
    return Packages.of(root)


def packages() -> Packages:
    """The packages of the project the steps run in (the cwd)."""
    return packages_at(Path.cwd().resolve())
