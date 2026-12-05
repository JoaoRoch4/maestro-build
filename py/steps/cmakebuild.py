"""vcpkg, CMake's configure and build of one target."""

from __future__ import annotations

import time
from pathlib import Path

from .common import (
    Failure, available_mb, build_jobs, native, step, stream, termux,
)
from .apkoutput import ApkOutput
from .gradle import Gradle
from .targets import Target

# What a clean build keeps of its build dir.
KEEP_ON_CLEAN = "unitybuild"

# What vcpkg install depends on: these files, and everything in the project's
# overlay ports and triplets (vcpkg_inputs()).
VCPKG_INPUTS = ("vcpkg.json", "vcpkg-configuration.json", "CMakePresets.json")
VCPKG_FOLDERS = ("ports", "triplets")


class CMakeBuild:
    """One target's build: its dir cleaned when it must be, vcpkg's
    libraries, CMake's configure, then the build (C++, QML, and for the APK
    androiddeployqt and Gradle), each only when needed."""

    def __init__(self, target: Target) -> None:
        self.target = target

    @staticmethod
    def vcpkg_inputs() -> list[Path]:
        """What a vcpkg install is current with: VCPKG_INPUTS, and every
        file and folder of ports/ and triplets/ (a folder's date changes when
        a file in it is removed). A list of named files missed a new port or
        patch until 2026-11-14."""
        inputs = [Path(name) for name in VCPKG_INPUTS if Path(name).exists()]
        for folder in map(Path, VCPKG_FOLDERS):
            if folder.exists():
                inputs += [folder, *sorted(folder.rglob("*"))]
        return inputs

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
        """vcpkg.json's libraries for the preset's triplet, when needed."""
        if not Path("vcpkg.json").exists():
            return
        target = self.target
        settings = target.configure_preset()
        variables = settings["cacheVariables"]
        root = target.vcpkg_root()
        if root is None:
            raise Failure(f"preset {target.preset}: its CMAKE_TOOLCHAIN_FILE "
                          "is not vcpkg's vcpkg.cmake")
        vcpkg = root / "vcpkg"
        triplet = variables["VCPKG_TARGET_TRIPLET"]
        host = variables["VCPKG_HOST_TRIPLET"]
        # A CMake list: the project's triplets/ and Termux's ~/vcpkg-triplets.
        source = Path.cwd()  # The project's root: main() went there first.
        overlays = [Path(folder.replace("${sourceDir}", str(source)))
                    for folder in variables["VCPKG_OVERLAY_TRIPLETS"].split(";")]
        # The project's own ports (ports/ffmpeg: FFmpeg with NEON assembly).
        ports = [Path(folder.replace("${sourceDir}", str(source)))
                 for folder in variables.get("VCPKG_OVERLAY_PORTS",
                                             "").split(";")
                 if folder]
        if not vcpkg.exists():
            raise Failure(f"no vcpkg at {vcpkg} (Termux's, built from source: "
                          "vcpkg_bootstrap in ~/.termux_env.sh)")
        for name in (triplet, host):
            if not any((folder / f"{name}.cmake").exists()
                       for folder in (*overlays, root / "triplets",
                                      root / "triplets" / "community")):
                raise Failure(f"no vcpkg triplet {name}: neither in "
                              f"{', '.join(map(str, overlays))} "
                              f"nor among vcpkg's own")
        stamp = target.vcpkg_stamp
        if (stamp.exists() and
                all(stamp.stat().st_mtime >= path.stat().st_mtime
                    for path in self.vcpkg_inputs())):
            print("\n==> vcpkg: installed (the manifests, the presets, "
                  "ports/ and triplets/ unchanged since)")
            return
        environment = [f"{name}={value}" for name, value
                       in settings.get("environment", {}).items()]
        # vcpkg builds nproc + 1 jobs at once (9 here): as many as the
        # build's, for the memory (Android's low-memory killer).
        environment.append(f"VCPKG_MAX_CONCURRENCY={build_jobs()}")
        with step(f"vcpkg ({triplet})"):
            code, _ = stream(termux(
                *environment, str(vcpkg), "install", f"--vcpkg-root={root}",
                f"--triplet={triplet}", f"--host-triplet={host}",
                *(f"--overlay-triplets={folder}" for folder in overlays),
                *(f"--overlay-ports={folder}" for folder in ports),
                "--x-wait-for-lock",
                # Each port's buildtrees/ and packages/ emptied once it is
                # installed, restored from the binary cache too (1.4 GB of
                # packages/ for android-max, 2026-12-04); downloads/ stays,
                # and a port that fails keeps its logs.
                "--clean-buildtrees-after-build",
                "--clean-packages-after-build",
                f"--x-install-root={target.vcpkg_installed}"))
            if code != 0:
                raise Failure("vcpkg install failed (see the output above)")
        stamp.touch()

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
