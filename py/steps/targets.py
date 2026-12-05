"""The CMake presets built, and what CMakePresets.json and a build's cache say."""

from __future__ import annotations

import json
import os
import re
from dataclasses import dataclass
from pathlib import Path
from typing import Any

from .common import Failure, PREFIX, on_pc
from .variant import Variant


# run-termux.sh's log, in Termux's $TMPDIR (the container's /tmp too).
TERMUX_LOG = Path(f"{PREFIX}/tmp/qtmediaplayer.log")


PREVIEW_LOG = Path(f"{PREFIX}/tmp/qmlpreview.log")  # qml-preview.sh's.


# Every build dir lives in build/ (the user's request, 2026-12-03: "crie uma
# pasta build onde todos os build-* ficam e muda o build comum para
# build-no-op"), the cloud's too (build/build-ci, build/build-linux-ci): the
# preset android's (pc-android's on the PC) is build/build-no-op, every
# other preset's build/build-<name>, as CMakePresets.json's binaryDir.
BUILD_ROOT = Path("build")


def build_dir(name: str) -> Path:
    """A build dir by its name (build-max), in BUILD_ROOT."""
    return BUILD_ROOT / name


# What a preset's values take from the environment (the presets pc-*).
ENV_MACRO = re.compile(r"\$env\{(\w+)\}")


def expand(value: str) -> str:
    """A preset value with $env{NAME} and ${sourceDir} as CMake expands them
    (the root: main() went there first)."""
    value = ENV_MACRO.sub(lambda found: os.environ.get(found.group(1), ""),
                          value)
    return value.replace("${sourceDir}", str(Path.cwd()))


@dataclass(frozen=True)
class Target:
    """A configure preset of CMakePresets.json and its build directory."""

    preset: str
    build_dir: Path
    parts: str  # What its build step builds, for the step's name.
    # A Debug build: Gradle's assembleDebug makes the debuggable APK.
    debuggable: bool = False
    # Its package's suffix, when debuggable.
    suffix: str = ".debug"
    # Built by GitHub Actions: the workflow's input variant (release, debug,
    # relDbg, max); "" for a build here.
    cloud: str = ""

    @property
    def workflow(self) -> str:
        """The workflow that builds a cloud target: the app for Termux:X11's
        (build-termux.yml) or the APK's (build-apk.yml)."""
        return "build-termux.yml" if self.is_termux else "build-apk.yml"

    @property
    def is_termux(self) -> bool:
        """For Termux:X11 (a termux preset, here or in the cloud)."""
        return self.preset.startswith("termux")

    @property
    def variant(self) -> Variant:
        return Variant(self.debuggable, self.suffix)

    @property
    def cache(self) -> Path:
        return self.build_dir / "CMakeCache.txt"

    @property
    def vcpkg_installed(self) -> Path:
        """Where vcpkg.cmake installs the manifest (${CMAKE_BINARY_DIR})."""
        return self.build_dir / "vcpkg_installed"

    @property
    def vcpkg_stamp(self) -> Path:
        return self.vcpkg_installed / ".buildApk-installed"

    @property
    def unsigned_apk(self) -> Path:
        """What Gradle made: assembleRelease's unsigned APK, or
        assembleDebug's (already signed by Gradle with the debug key, and
        signed again with it by sign())."""
        outputs = self.build_dir / "android-build/build/outputs/apk"
        if self.debuggable:
            return outputs / "debug/android-build-debug.apk"
        return outputs / "release/android-build-release-unsigned.apk"

    @property
    def signed_apk(self) -> Path:
        return self.build_dir / "android-build" / self.variant.signed_name

    @property
    def uses_gradle(self) -> bool:
        """The APK's builds (androiddeployqt and Gradle), not Termux's."""
        return "Gradle" in self.parts

    def configure_preset(self) -> dict[str, Any]:
        """Its configure preset from CMakePresets.json, with what it
        inherits (cacheVariables and environment merged, its own last)."""
        presets = json.loads(Path("CMakePresets.json").read_text(
            encoding="utf-8"))
        by_name: dict[str, dict[str, Any]] = {
            found["name"]: found for found in presets["configurePresets"]}

        def merge(base: dict[str, Any],
                  over: dict[str, Any]) -> dict[str, Any]:
            result = {**base, **over}
            for key in ("cacheVariables", "environment"):
                result[key] = {**base.get(key, {}), **over.get(key, {})}
            return result

        def resolve(name: str) -> dict[str, Any]:
            if name not in by_name:
                raise Failure(f"CMakePresets.json has no configure preset "
                              f"{name!r}")
            found = by_name[name]
            parents = found.get("inherits", [])
            merged: dict[str, Any] = {}
            for parent in [parents] if isinstance(parents, str) else parents:
                merged = merge(merged, resolve(parent))
            return merge(merged, found)

        resolved = resolve(self.preset)
        for key in ("cacheVariables", "environment"):
            resolved[key] = {name: expand(value) if isinstance(value, str)
                             else value
                             for name, value in resolved[key].items()}
        return resolved

    def vcpkg_root(self) -> Path | None:
        """The vcpkg of its toolchain (CMAKE_TOOLCHAIN_FILE is
        <vcpkg>/scripts/buildsystems/vcpkg.cmake); None without one."""
        toolchain = self.configure_preset()["cacheVariables"].get(
            "CMAKE_TOOLCHAIN_FILE")
        if not isinstance(toolchain, str) or not toolchain.endswith(
                "vcpkg.cmake"):
            return None
        return Path(toolchain).parents[2]

    def cached(self, name: str) -> str | None:
        """A variable's value in its CMake cache; None without one."""
        if not self.cache.exists():
            return None
        for line in self.cache.read_text(encoding="utf-8",
                                         errors="replace").splitlines():
            if line.startswith(f"{name}:") and "=" in line:
                return line.split("=", 1)[1]
        return None


APK = Target("android", build_dir("build-no-op"), "C++, QML, Gradle")


TERMUX = Target("termux", build_dir("build-termux"), "C++, QML")


APK_MAX = Target("android-max", build_dir("build-max"), "C++, QML, Gradle")


# The debuggable APK (-D): the C++ in Debug, in build/build-debug/.
APK_DEBUG = Target("android-debug", build_dir("build-debug"),
                   "C++ (Debug), QML, Gradle", debuggable=True)


# A debuggable APK with its C++ optimized and full debug info (-X), in
# build/build-relwithdebinfo/: com.rocha.owlview.reldebug (.relDbg until
# OwlView), a third app beside the other two (2026-11-20).
APK_RELDEBUG = Target("android-relwithdebinfo",
                      build_dir("build-relwithdebinfo"),
                      "C++ (RelWithDebInfo), QML, Gradle", debuggable=True,
                      suffix=".reldebug")


TERMUX_MAX = Target("termux-max", build_dir("build-termux-max"), "C++, QML")


# -tD and -tX (2026-11-20): Termux:X11's Debug and RelWithDebInfo builds.
TERMUX_DEBUG = Target("termux-debug", build_dir("build-termux-debug"),
                      "C++ (Debug), QML")


TERMUX_RELDEBUG = Target("termux-reldbg", build_dir("build-termux-reldbg"),
                         "C++ (RelWithDebInfo), QML")


TERMUX_PREVIEW = Target("termux-preview", build_dir("build-termux-preview"),
                        "C++, QML")


# On the PC (on_pc()): the same four APKs from the presets pc-*, in the same
# build dirs (the PC's own checkout).
PC_APK = Target("pc-android", build_dir("build-no-op"), "C++, QML, Gradle")


PC_APK_MAX = Target("pc-android-max", build_dir("build-max"),
                    "C++, QML, Gradle")


PC_APK_DEBUG = Target("pc-android-debug", build_dir("build-debug"),
                      "C++ (Debug), QML, Gradle", debuggable=True)


PC_APK_RELDEBUG = Target("pc-android-relwithdebinfo",
                         build_dir("build-relwithdebinfo"),
                         "C++ (RelWithDebInfo), QML, Gradle", debuggable=True,
                         suffix=".reldebug")


def for_here(target: Target) -> Target:
    """The target as this machine builds it: on the PC, an APK's pc-*
    preset."""
    if not on_pc():
        return target
    return {APK: PC_APK, APK_MAX: PC_APK_MAX, APK_DEBUG: PC_APK_DEBUG,
            APK_RELDEBUG: PC_APK_RELDEBUG}.get(target, target)


# --cloud: the APK GitHub Actions built (.github/workflows/build-apk.yml), its
# artifact downloaded where unsigned_apk looks.
CLOUD = Target("android-ci-max", build_dir("build-cloud"), "GitHub Actions",
               cloud="release")


# --cloud --all: the debuggable APKs too, each from a run with the input
# variant (presets android-ci-debug and android-ci-relwithdebinfo), signed by
# Gradle with the runner's debug key and here again with Termux's.
CLOUD_DEBUG = Target("android-ci-debug", build_dir("build-cloud-debug"),
                     "GitHub Actions", debuggable=True, cloud="debug")


CLOUD_RELDEBUG = Target("android-ci-relwithdebinfo",
                        build_dir("build-cloud-relwithdebinfo"),
                        "GitHub Actions",
                        debuggable=True, suffix=".reldebug", cloud="relDbg")


# --termux --cloud (2026-11-20): the app for Termux:X11 built by
# build-termux.yml in termux-docker, its executable downloaded into the build
# dir run-termux.sh opens; one per termux preset.
TERMUX_CLOUD = Target("termux", build_dir("build-termux-cloud"),
                      "GitHub Actions", cloud="release")


TERMUX_CLOUD_DEBUG = Target("termux-debug",
                            build_dir("build-termux-debug-cloud"),
                            "GitHub Actions", cloud="debug")


TERMUX_CLOUD_MAX = Target("termux-max", build_dir("build-termux-max-cloud"),
                          "GitHub Actions", cloud="max")


TERMUX_CLOUD_RELDEBUG = Target("termux-reldbg",
                               build_dir("build-termux-reldbg-cloud"),
                               "GitHub Actions", cloud="relDbg")


def artifact(target: Target) -> str:
    """The name its workflow uploads a cloud target's build under."""
    if target.is_termux:
        return f"MediaPlayerApp-termux-{target.cloud}"
    return ("MediaPlayerApp-unsigned" if target.cloud == "release"
            else f"MediaPlayerApp-{target.cloud}")


def artifact_file(target: Target) -> Path:
    """Where the downloaded artifact's file lands: the APK where
    unsigned_apk looks, or the Termux executable's tarball in the build dir
    (unpacked there)."""
    if target.is_termux:
        return target.build_dir / f"MediaPlayerApp-{target.preset}.tar.gz"
    return target.unsigned_apk

