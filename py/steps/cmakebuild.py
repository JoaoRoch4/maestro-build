"""vcpkg, CMake's configure and build of one target."""

from __future__ import annotations

import os
import time
from pathlib import Path

from .common import (
    Failure, available_mb, build_jobs, native, step, stream,
)
from .apkoutput import ApkOutput
from .gradle import Gradle
from .targets import Target

# What a clean build keeps of its build dir.
KEEP_ON_CLEAN = "unitybuild"

class CMakeBuild:
    """One target's build: its dir cleaned when it must be, vcpkg's
    libraries, CMake's configure, then the build (C++, QML, and for the APK
    androiddeployqt and Gradle), each only when needed."""

    def __init__(self, target: Target) -> None:
        self.target = target

    def clean(self, asked: bool) -> None:
        """Deletes the build dir when asked, or when its toolchain isn't the
        preset's."""
        folder = self.target.build_dir
        toolchain = self.target.configure_preset()["cacheVariables"].get(
            "CMAKE_TOOLCHAIN_FILE")
        old = self.target.cached("CMAKE_TOOLCHAIN_FILE")
        if not asked:
            if old is None or old == toolchain:
                return
            print(f"\n{folder}/ was configured with the toolchain {old}, and "
                  f"the preset now has {toolchain}: CMake keeps the old one "
                  f"on an existing cache, so {folder}/ starts over",
                  flush=True)
        with step("clean"):
            if not folder.exists():
                return
            # Everything but unitybuild/: the unity blocks and their compile
            # times (cmake/unity_blocks.py), so the clean build packs the same
            # blocks and ccache finds them (the user, 2026-11-23: "guarda
            # dentro da pasta de build tipo build/build-max/unitybuild").
            command = native("find", str(folder), "-mindepth", "1",
                             "-maxdepth", "1", "!", "-name", KEEP_ON_CLEAN,
                             "-exec", "rm", "-rf", "{}", "+")
            if stream(command)[0] != 0:
                raise Failure(f"could not empty {folder}/")

    def vcpkg_install(self) -> None:
        """vcpkg.json's libraries for the preset's triplet, when needed: C++
        since 2026-12-05 (maestro's src/vcpkgstep.cpp, `maestro step vcpkg
        <preset>`), which prints its own step."""
        maestro = os.environ.get("MAESTRO_BIN")
        if not maestro:
            raise Failure("the vcpkg step is maestro's C++ now: run the "
                          "build from maestro (no MAESTRO_BIN here)")
        if stream([maestro, "step", "vcpkg", self.target.preset])[0] != 0:
            raise Failure("vcpkg install failed (see the output above)")

    def configure(self) -> None:
        """cmake --preset, when no configure has finished yet or the preset
        changed. A failed generate step leaves the cache without build.ninja
        (-D's first configure, 2026-11-14), and ninja can't build from it."""
        target = self.target
        if (target.cache.exists() and
                (target.build_dir / "build.ninja").exists() and
                target.cache.stat().st_mtime >=
                Path("CMakePresets.json").stat().st_mtime):
            print(f"\n==> configure: {target.build_dir}/ is configured "
                  "(ninja reruns CMake when a CMakeLists.txt or the vcpkg "
                  "manifest changes)")
            return
        with step("configure"):
            if stream(native("cmake", "--preset", target.preset))[0] != 0:
                raise Failure(f"cmake --preset {target.preset} failed")

    def build(self, jobs: int | None = None, verbose: bool = False) -> None:
        """C++ and QML, and for the APK androiddeployqt and Gradle, up to the
        unsigned APK; `jobs` compile jobs (--jobs), else as memory
        allows. The APK step's whole output goes to a file of its own
        (ApkOutput), the screen gets its gist unless `verbose`."""
        target = self.target
        jobs = jobs or build_jobs()
        print(f"\n({jobs} compile jobs, {available_mb()} MB free)")
        command = native("cmake", "--build", "--preset", target.preset,
                         "-j", str(jobs))
        began = time.time()
        output = ApkOutput(target, began, verbose)
        with step(f"build ({target.parts})"):
            code, lines = stream(command, output.show)
            if code != 0 and any("Pointer tag" in line for line in lines):
                print("\nld.lld hit Android's random 'Pointer tag' abort; "
                      "building again", flush=True)
                code, lines = stream(command, output.show)
            ran_apk = output.close()
            if code != 0:
                if target.uses_gradle and ran_apk:
                    output.tail()
                    Gradle.daemon_tail()
                raise Failure("the build failed (see the output above)")
        if target.uses_gradle:
            Gradle.summary(lines, began, output)
