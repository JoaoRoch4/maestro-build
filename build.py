#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""Sets up and builds maestro on any of four package managers.

The user, 2026-12-18: "Crie um .py que configura e compila o maestro em apt,
apk, dnf e pkg" (and before, 2026-12-05: "faz um build.py para detectar qual
plataforma está chamando o build do maestro"). One script, four systems:

  apt  Debian and Ubuntu (clang from apt.llvm.org, as maestro.yml does)
  apk  Alpine (musl)
  dnf  Fedora (the proot's container, preset fedora)
  pkg  Termux, natively on the phone (preset termux)

Each run does, in order, and stops at the first step that fails:

  1. the system's packages (the compiler, CMake, Ninja, ccache, git, what
     vcpkg's ports build with), through the system's package manager;
  2. vcpkg, at the commit the phone and the cloud use (.github/vcpkg-commit),
     where the preset looks for it, cloned and bootstrapped when missing;
  3. the tests' build and ctest, then maestro's own build and its install
     (CLAUDE.md's rule 5: one chain, so a failed test never installs);
  4. what an editor needs: compile_commands.json at the root (a link to the
     database of the folder that has every file) for clangd, and
     maestro.code-workspace for VS Code (the user, 2026-12-18: "Faz ele gerar
     compile commands pro clangd e workspace vscode").

The presets stay the same: fedora (and fedora-tests) on apt, apk and dnf,
with this machine's compiler and vcpkg triplet passed on the command line as
maestro.yml does; termux (and termux-tests) on pkg. So `maestro self`, which
only configures a folder without a CMakeCache.txt, rebuilds the same folders
with the same compiler afterwards.

  ./build.py               # everything
  ./build.py --list        # what it found and what it would do, changing nothing
  ./build.py --dry-run     # the commands, without running them
  ./build.py --no-tests    # only maestro and its install
  ./build.py --pm apk      # another package manager than the one detected
  ./build.py --ide         # only configure, the link and the workspace (no build)
  ./build.py --cloud       # GitHub Actions builds it, this machine only installs it

--cloud (the user, 2026-12-26: "Adiciona a comp no gh no .py do maestro") needs
only gh, logged in: no compiler, no vcpkg. It takes the branch checked out here
as GitHub has it, finds the run that builds that commit or starts one, follows
it, downloads this system's executable (the CLOUD table) into build-cloud/ and
installs it once it opens here. Stopped halfway, the same line goes on with the
same run.

In the proot's Fedora, `./build.py` builds the Linux program (preset fedora)
inside proot, which is slow; the phone's own maestro is the Termux one:
`native python3 build.py` (Termux's Python, so the pkg row).

The workspace names this side's paths: write it on the side whose VS Code
opens it (Termux's code-oss runs natively, so `native python3 build.py --ide`
for it, even when the folder is the proot's).
"""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import time
import urllib.error
import urllib.request
from collections.abc import Callable, Sequence
from dataclasses import dataclass, field
from pathlib import Path

SOURCE = Path(__file__).resolve().parent
"""The repository: this script lives at its root."""

LLVM = 23
"""The LLVM of the phone's ~/llvm-23, of maestro.yml and of Fedora's preset."""

MIN_CLANG = 21
"""Older clangs lack C++23 pieces maestro uses (a warning, not a refusal)."""

MIN_CMAKE = (3, 28)
"""CMakeLists.txt's cmake_minimum_required."""

TERMUX_PREFIX = Path("/data/data/com.termux/files/usr")
TERMUX_HOME = Path("/data/data/com.termux/files/home")


# ---------------------------------------------------------------------------
# Running commands


@dataclass
class Ctx:
    """What every step needs: the options, the environment and the sudo prefix."""

    args: argparse.Namespace
    env: dict[str, str] = field(default_factory=lambda: dict(os.environ))
    sudo: list[str] = field(default_factory=list[str])

    def run(self, cmd: Sequence[str | Path], *, root: bool = False) -> None:
        """Runs a command, printed first; a failure ends the script with its code."""
        line = [*(self.sudo if root else []), *map(str, cmd)]
        print("$ " + shlex.join(line), flush=True)
        if self.args.dry_run:
            return
        code = subprocess.run(line, env=self.env).returncode
        if code != 0:
            sys.exit(f"build.py: failed ({code}): {shlex.join(line)}")

    def write_root(self, path: Path, data: bytes) -> None:
        """Writes a file only root may write (an apt source), through sudo tee."""
        print(f"$ {shlex.join([*self.sudo, 'tee', str(path)])} <<< ({len(data)} bytes)")
        if self.args.dry_run:
            return
        subprocess.run([*self.sudo, "mkdir", "-p", str(path.parent)], check=True)
        subprocess.run(
            [*self.sudo, "tee", str(path)], input=data, stdout=subprocess.DEVNULL, check=True
        )


def output(cmd: Sequence[str | Path]) -> str:
    """A command's standard output, or "" when it fails or doesn't exist."""
    try:
        done = subprocess.run(
            [str(c) for c in cmd], capture_output=True, text=True, check=False
        )
    except OSError:
        return ""
    return done.stdout if done.returncode == 0 else ""


def step(title: str) -> None:
    print(f"\n== {title}", flush=True)


def newest(names: Sequence[str], pattern: str) -> str | None:
    """Among versioned package names (clang-18, clang-23), the highest version.

    pattern has one group, the number: r"clang-(\\d+)" picks "clang-23".
    """
    found = [
        (int(m.group(1)), m.group(0))
        for name in names
        if (m := re.fullmatch(pattern, name.strip()))
    ]
    return max(found)[1] if found else None


# ---------------------------------------------------------------------------
# apt: Debian and Ubuntu


def apt_codename() -> str:
    """The release's code name (noble, trixie), from /etc/os-release."""
    fields = os_release()
    return fields.get("VERSION_CODENAME") or fields.get("UBUNTU_CODENAME", "")


def apt_llvm(ctx: Ctx) -> None:
    """Adds LLVM's own apt repository, as .github/llvm-apt.sh does in the cloud.

    Debian and Ubuntu ship an older clang; apt.llvm.org has clang 23 for most
    releases (noble, jammy, trixie, bookworm…). A release it doesn't serve
    keeps the distribution's newest clang (apt_extras).
    """
    codename = apt_codename()
    base = f"https://apt.llvm.org/{codename}"
    suite = f"llvm-toolchain-{codename}-{LLVM}"
    try:
        urllib.request.urlopen(f"{base}/dists/{suite}/Release", timeout=20).close()
        key = urllib.request.urlopen(f"{base}/../llvm-snapshot.gpg.key", timeout=20).read()
    except (urllib.error.URLError, TimeoutError) as error:
        print(f"apt.llvm.org has no clang {LLVM} for '{codename}' ({error}): the distribution's clang")
        return
    keyring = Path("/etc/apt/keyrings/apt.llvm.org.asc")
    ctx.write_root(keyring, key)
    source = f"deb [signed-by={keyring}] {base}/ {suite} main\n"
    ctx.write_root(Path(f"/etc/apt/sources.list.d/llvm-{LLVM}.list"), source.encode())
    ctx.run(["apt-get", "update", "-q"], root=True)


def apt_extras(ctx: Ctx) -> list[str]:
    """clang 23 (or the newest clang there is) and the newest g++.

    clang compiles against the newest libstdc++ it finds, and C++23
    (std::ranges::to, <print>) wants libstdc++ 14 at least: Ubuntu 24.04's
    default g++ is 13, its g++-14 a package of its own.
    """
    names = output(["apt-cache", "pkgnames"]).splitlines()
    wanted = f"clang-{LLVM}"
    clang = wanted if wanted in names else newest(names, r"clang-(\d+)")
    gxx = newest(names, r"g\+\+-(\d+)")
    # The clangd of the same LLVM, for the editor (apt.llvm.org's clangd-23).
    clangd = clang and clang.replace("clang-", "clangd-", 1)
    return [name for name in (clang, gxx, clangd if clangd in names else None) if name]


# ---------------------------------------------------------------------------
# apk: Alpine


def apk_extras(ctx: Ctx) -> list[str]:
    """The newest versioned clang (clang23 on Alpine 3.25) and its clangd.

    Alpine keeps clangd in clang<N>-extra-tools.
    """
    names = [line.split()[0] for line in output(["apk", "search", "clang"]).splitlines() if line]
    clang = newest(names, r"clang(\d+)-[\d.]+-r\d+")
    if not clang:
        return ["clang", "clang-extra-tools"]
    name = re.sub(r"-[\d.]+-r\d+$", "", clang)
    return [name, f"{name}-extra-tools"]


def no_extras(ctx: Ctx) -> list[str]:
    return []


def no_prepare(ctx: Ctx) -> None:
    pass


# ---------------------------------------------------------------------------
# The four package managers


@dataclass(frozen=True)
class Manager:
    """One package manager: how to install, what, and which preset and vcpkg.

    A row of the MANAGERS table below; nothing else in the script asks which
    system it is on (maestro's rule 11, tables instead of if/else ladders).
    """

    name: str
    system: str
    preset: str
    """The configure preset of CMakePresets.json (the tests' is <preset>-tests)."""
    refresh: tuple[str, ...]
    """Updates the package index (empty: install does it)."""
    install: tuple[str, ...]
    needs_root: bool
    packages: tuple[str, ...]
    vcpkg_root: Path
    """Where the preset's CMAKE_TOOLCHAIN_FILE expects vcpkg."""
    bootstrap: tuple[str, ...]
    linux_triplet: bool
    """Passes <arch>-linux to the preset (the termux preset keeps arm64-termux)."""
    reads_dot_clangd: bool = False
    """The committed .clangd fits (Termux's database, the android target).

    Elsewhere the workspace starts clangd with --enable-config=false: the
    .clangd adds --target=aarch64-unknown-linux-android24, which turns a Linux
    build's headers into Android's (--compile-commands-dir alone already wins
    over its CompilationDatabase, checked with clangd 23 on 2026-12-18).
    """
    prepare: Callable[[Ctx], None] = no_prepare
    """Before the extras: adds a repository (apt.llvm.org)."""
    extras: Callable[[Ctx], list[str]] = no_extras
    """Versioned packages chosen at run time (clang-23, g++-14)."""


# What vcpkg and its ports build with, on every Linux: vcpkg wants curl, zip,
# unzip, tar, git and pkg-config; OpenSSL's port runs Perl's Configure and
# make; the ports' kernel headers.
MANAGERS = {
    m.name: m
    for m in (
        Manager(
            name="apt",
            system="Debian / Ubuntu",
            preset="fedora",
            refresh=("apt-get", "update", "-q"),
            install=("apt-get", "install", "-y", "--no-install-recommends"),
            needs_root=True,
            packages=(
                "build-essential", "ca-certificates", "curl", "git", "zip",
                "unzip", "tar", "pkg-config", "cmake", "ninja-build", "ccache",
                "perl", "python3", "linux-libc-dev",
            ),
            vcpkg_root=Path.home() / ".local/share/vcpkg",
            bootstrap=("-disableMetrics",),
            linux_triplet=True,
            prepare=apt_llvm,
            extras=apt_extras,
        ),
        Manager(
            name="apk",
            system="Alpine",
            preset="fedora",
            refresh=("apk", "update"),
            install=("apk", "add"),
            needs_root=True,
            packages=(
                "build-base", "linux-headers", "bash", "ca-certificates", "curl",
                "git", "zip", "unzip", "tar", "pkgconf", "cmake", "samurai",
                "ccache", "perl", "python3",
            ),
            vcpkg_root=Path.home() / ".local/share/vcpkg",
            # On Alpine bootstrap-vcpkg.sh picks the musl build by itself
            # (and builds vcpkg from source on aarch64).
            bootstrap=("-disableMetrics",),
            linux_triplet=True,
            extras=apk_extras,
        ),
        Manager(
            name="dnf",
            # Fedora Rawhide, the proot's (the user, 2026-12-18: "tem que ser
            # o Fedora rawhide"); a stable release takes the same packages.
            system="Fedora Rawhide",
            preset="fedora",
            refresh=(),
            install=("dnf", "install", "-y", "--setopt=install_weak_deps=False"),
            needs_root=True,
            # No clang-tools-extra (Fedora's clangd): in the proot it would
            # come before Termux's clangd on the PATH, which the Android
            # projects need (the home CLAUDE.md); the workspace takes the
            # clangd there is.
            packages=(
                "clang", "gcc-c++", "make", "ca-certificates", "curl", "git",
                "zip", "unzip", "tar", "pkgconf-pkg-config", "cmake",
                "ninja-build", "ccache", "perl", "python3",
            ),
            vcpkg_root=Path.home() / ".local/share/vcpkg",
            bootstrap=("-disableMetrics",),
            linux_triplet=True,
        ),
        Manager(
            name="pkg",
            system="Termux",
            preset="termux",
            refresh=(),
            install=("pkg", "install", "-y"),
            needs_root=False,
            # patchelf: vcpkg's RPATH fixup on Termux (the home CLAUDE.md).
            packages=(
                "clang", "llvm", "make", "curl", "git", "zip", "unzip", "tar",
                "pkg-config", "cmake", "ninja", "ccache", "perl", "python",
                "patchelf",
            ),
            vcpkg_root=TERMUX_HOME / "vcpkg",
            # -musl sends bootstrap-vcpkg.sh down the source path: its arm64
            # download is a glibc binary, "not found" on Bionic.
            bootstrap=("-musl", "-disableMetrics"),
            linux_triplet=False,
            reads_dot_clangd=True,
        ),
    )
}


def os_release() -> dict[str, str]:
    """/etc/os-release as a dictionary (empty on Termux, which has none)."""
    path = Path("/etc/os-release")
    if not path.exists():
        return {}
    fields: dict[str, str] = {}
    for line in path.read_text().splitlines():
        key, sep, value = line.partition("=")
        if sep:
            fields[key] = value.strip().strip('"')
    return fields


# Which manager an os-release ID (or ID_LIKE) means.
DISTROS = {
    "debian": "apt", "ubuntu": "apt", "alpine": "apk",
    "fedora": "dnf", "rhel": "dnf", "centos": "dnf",
}


def detect() -> str:
    """The package manager of the system this Python runs on.

    Termux's own Python lives under its prefix; the proot's Fedora Python is
    /usr/bin/python3 even though the phone's Termux is around it.
    """
    if sys.prefix.startswith(str(TERMUX_PREFIX)):
        return "pkg"
    fields = os_release()
    for distro in [fields.get("ID", ""), *fields.get("ID_LIKE", "").split()]:
        if distro in DISTROS:
            return DISTROS[distro]
    tools = {"apt-get": "apt", "apk": "apk", "dnf": "dnf"}
    for tool, name in tools.items():
        if shutil.which(tool):
            return name
    sys.exit("build.py: no apt, apk, dnf or Termux here (--pm picks one)")


# ---------------------------------------------------------------------------
# The compiler


def clang_version(path: Path) -> int:
    """The major version a clang++ answers to --version (0: not a clang)."""
    match = re.search(r"clang version (\d+)", output([path, "--version"]))
    return int(match.group(1)) if match else 0


def preset_path(preset: str, variable: str) -> Path | None:
    """A path the preset's cacheVariables name, with $env{HOME} expanded."""
    presets = json.loads((SOURCE / "CMakePresets.json").read_text())["configurePresets"]
    entry = next((p for p in presets if p["name"] == preset), None)
    value = entry and entry.get("cacheVariables", {}).get(variable)
    return Path(value.replace("$env{HOME}", str(Path.home()))) if value else None


def real_dir(path: Path) -> Path:
    """The path with its folder's links resolved, but not the file's own.

    Rawhide's /usr/sbin is a link to /usr/bin, so `which` may answer
    /usr/sbin/clang++-23; the file itself stays a link, because clang picks
    its C++ mode from the name it was called by (clang++, not clang).
    """
    return Path(os.path.realpath(path.parent)) / path.name


def find_clang(manager: Manager, chosen: str | None) -> Path | None:
    """The clang++ to build with.

    In order: --cxx; clang 23 by its versioned name or the phone's ~/llvm-23
    (the LLVM of every preset; another one is a change only the user asks
    for); the preset's own compiler; then the newest clang++ on the PATH.
    """
    if chosen:
        return Path(chosen)
    named = [
        shutil.which(f"clang++-{LLVM}"),
        str(TERMUX_HOME / f"llvm-{LLVM}/bin/clang++"),
        str(Path.home() / f"llvm-{LLVM}/bin/clang++"),
        str(preset_path(manager.preset, "CMAKE_CXX_COMPILER") or ""),
    ]
    for candidate in named:
        if candidate and Path(candidate).is_file() and clang_version(Path(candidate)):
            return real_dir(Path(candidate))
    on_path = [
        Path(d) / f
        for d in os.environ.get("PATH", "").split(os.pathsep)
        if Path(d).is_dir()
        for f in os.listdir(d)
        if re.fullmatch(r"clang\+\+(-\d+)?", f)
    ]
    versions = [(clang_version(p), str(p)) for p in on_path]
    best = max((v for v in versions if v[0]), default=None)
    return real_dir(Path(best[1])) if best else None


def c_sibling(cxx: Path) -> Path:
    """clang++-23 -> clang-23: the C compiler beside it, for vcpkg's C ports."""
    return cxx.with_name(cxx.name.replace("clang++", "clang"))


def find_clangd(cxx: Path) -> Path | None:
    """The clangd of the compiler's LLVM, else any clangd.

    By its versioned name (clangd-23), in the LLVM folders of apt.llvm.org,
    Alpine, the proot's release (~/.local/share/llvm-23) and the phone's
    ~/llvm-23, beside the compiler (Fedora's /usr/bin/clangd), then whatever
    clangd the PATH has (a /usr/bin/clangd beside clang++-23 may be older).
    """
    major = clang_version(cxx) or LLVM
    named = [
        shutil.which(f"clangd-{major}") or "",
        f"/usr/lib/llvm-{major}/bin/clangd",
        f"/usr/lib/llvm{major}/bin/clangd",
        str(Path.home() / f".local/share/llvm-{major}/bin/clangd"),
        str(TERMUX_HOME / f"llvm-{major}/bin/clangd"),
        str(cxx.parent / "clangd"),
        shutil.which("clangd") or "",
    ]
    found = next((c for c in named if c and Path(c).is_file()), None)
    return real_dir(Path(found)) if found else None


# ---------------------------------------------------------------------------
# The steps


def packages(ctx: Ctx, manager: Manager) -> None:
    step(f"{manager.system}'s packages ({manager.name})")
    if manager.refresh:
        ctx.run(manager.refresh, root=manager.needs_root)
    ctx.run([*manager.install, *manager.packages], root=manager.needs_root)
    manager.prepare(ctx)
    extras = manager.extras(ctx)
    if extras:
        ctx.run([*manager.install, *extras], root=manager.needs_root)


def vcpkg(ctx: Ctx, manager: Manager) -> None:
    """vcpkg where the preset expects it, with the baseline's commit.

    An existing checkout is never moved (on the phone ~/vcpkg is OwlView's as
    well): only fetched when it lacks the baseline, which vcpkg needs to read
    the versions of vcpkg-configuration.json.
    """
    step(f"vcpkg ({manager.vcpkg_root})")
    root = manager.vcpkg_root
    commit = (SOURCE / ".github/vcpkg-commit").read_text().strip()
    if not (root / ".git").exists():
        ctx.run(["git", "clone", "--filter=blob:none", "https://github.com/microsoft/vcpkg", root])
        ctx.run(["git", "-C", root, "checkout", "-q", commit])
    elif not output(["git", "-C", root, "cat-file", "-t", commit]).strip():
        ctx.run(["git", "-C", root, "fetch", "-q", "origin"])
    if not (root / "vcpkg").exists():
        ctx.run([root / "bootstrap-vcpkg.sh", *manager.bootstrap])
    # Files a port downloads that GitHub kept refusing the runners
    # (.github/vcpkg-downloads/README.md): vcpkg takes them by SHA-512.
    downloads = root / "downloads"
    for patch in sorted((SOURCE / ".github/vcpkg-downloads").glob("*.patch")):
        if not (downloads / patch.name).exists():
            print(f"$ cp {patch} {downloads}/")
            if not ctx.args.dry_run:
                downloads.mkdir(parents=True, exist_ok=True)
                shutil.copy2(patch, downloads / patch.name)


def cmake_version() -> tuple[int, ...]:
    match = re.search(r"cmake version (\d+)\.(\d+)", output(["cmake", "--version"]))
    return tuple(int(g) for g in match.groups()) if match else ()


def arch() -> str:
    """This machine's processor, by vcpkg's name (arm64 on the phone)."""
    arches = {"x86_64": "x64", "amd64": "x64", "aarch64": "arm64", "arm64": "arm64"}
    machine = platform.machine().lower()
    if machine not in arches:
        sys.exit(f"build.py: no vcpkg triplet known for '{machine}'")
    return arches[machine]


def triplet() -> str:
    """vcpkg's <arch>-linux for this machine (arm64-linux on the phone's proot)."""
    return f"{arch()}-linux"


def binary_dir(preset: str) -> Path:
    """The preset's binaryDir: build-<preset> (CMakePresets.json)."""
    return SOURCE / f"build-{preset}"


def build(ctx: Ctx, manager: Manager, cxx: Path) -> None:
    """The tests' folder, ctest, then maestro's folder and its install.

    A folder is configured only without a CMakeCache.txt (as maestro self
    does) or with --reconfigure: a configure runs vcpkg's install again.
    """
    jobs = str(ctx.args.jobs)
    defines = [f"-DCMAKE_CXX_COMPILER={cxx}"]
    if manager.linux_triplet:
        defines += [f"-DVCPKG_TARGET_TRIPLET={triplet()}", f"-DVCPKG_HOST_TRIPLET={triplet()}"]
    presets = [manager.preset]
    if not ctx.args.no_tests:
        presets.insert(0, f"{manager.preset}-tests")
    for preset in presets:
        folder = binary_dir(preset)
        step(f"preset {preset} ({folder.name})")
        if ctx.args.reconfigure or not (folder / "CMakeCache.txt").exists():
            ctx.run(["cmake", "--preset", preset, *defines])
        if ctx.args.ide:
            continue
        ctx.run(["cmake", "--build", folder, "-j", jobs])
        if preset.endswith("-tests"):
            ctx.run(["ctest", "--test-dir", folder, "-j", jobs, "--no-tests=error",
                     "--output-on-failure"])
    if not ctx.args.no_install and not ctx.args.ide:
        step("install")
        ctx.run(["cmake", "--install", binary_dir(manager.preset)])


def database(manager: Manager, ctx: Ctx) -> Path:
    """The folder whose compile_commands.json the editor reads.

    The tests' folder has every file of src/ and tests/ (the program's has no
    test); without it (--no-tests on a fresh checkout), the program's.
    """
    tests = binary_dir(f"{manager.preset}-tests")
    program = binary_dir(manager.preset)
    if (tests / "compile_commands.json").exists() or (ctx.args.dry_run and not ctx.args.no_tests):
        return tests
    return program


def workspace(manager: Manager, cxx: Path, clangd: Path | None, db: Path) -> dict[str, object]:
    """maestro.code-workspace: the folder, clangd's settings, tasks and a debugger.

    clangd (the llvm-vs-code-extensions.vscode-clangd extension, on Open VSX
    too, for Termux's code-oss) reads the database chosen above and asks the
    compiler for its own include folders (--query-driver), so a clangd of
    another LLVM still sees this compiler's C++ library. Microsoft's C/C++
    IntelliSense is switched off, so the two don't both underline the code.
    """
    args = [
        f"--compile-commands-dir={db}",
        f"--query-driver={cxx}",
        "--background-index",
        "--header-insertion=never",
        "-j=2",
    ]
    if not manager.reads_dot_clangd:
        args.append("--enable-config=false")
    excluded = {"build-*/": True, "**/.cache": True, "**/node_modules": True}
    settings: dict[str, object] = {
        "clangd.arguments": args,
        "C_Cpp.intelliSenseEngine": "disabled",
        "cmake.useCMakePresets": "always",
        "cmake.configureOnOpen": False,
        "files.exclude": {"**/.cache": True},
        "search.exclude": excluded,
        "files.watcherExclude": excluded,
        "[cpp]": {
            "editor.defaultFormatter": "llvm-vs-code-extensions.vscode-clangd",
            "editor.formatOnSave": True,
        },
    }
    if clangd:
        settings["clangd.path"] = str(clangd)
    python = sys.executable

    def task(label: str, *extra: str, default: bool = False) -> dict[str, object]:
        entry: dict[str, object] = {
            "label": label,
            "type": "process",
            "command": python,
            "args": ["${workspaceFolder}/build.py", "--no-packages", *extra],
            "options": {"cwd": "${workspaceFolder}"},
            "problemMatcher": ["$gcc"],
        }
        if default:
            entry["group"] = {"kind": "build", "isDefault": True}
        return entry

    return {
        "folders": [{"path": "."}],
        "settings": settings,
        "extensions": {
            "recommendations": [
                "llvm-vs-code-extensions.vscode-clangd",
                "ms-vscode.cmake-tools",
                "vadimcn.vscode-lldb",
            ],
            "unwantedRecommendations": ["ms-vscode.cpptools"],
        },
        "tasks": {
            "version": "2.0.0",
            "tasks": [
                task("build.py: tests, maestro, install", default=True),
                task("build.py: maestro only", "--no-tests"),
                task("build.py: compile_commands and this workspace", "--ide"),
            ],
        },
        "launch": {
            "version": "0.2.0",
            "configurations": [
                {
                    "name": "maestro (CodeLLDB)",
                    "type": "lldb",
                    "request": "launch",
                    "program": str(binary_dir(manager.preset) / "maestro"),
                    "args": [],
                    "cwd": "${workspaceFolder}",
                    "terminal": "integrated",
                },
            ],
        },
    }


def ide(ctx: Ctx, manager: Manager, cxx: Path) -> None:
    """compile_commands.json at the root and maestro.code-workspace.

    Both are this machine's (absolute paths), so .gitignore leaves them out.
    The link is for tools that look at the root (clang-tidy, other editors);
    clangd in VS Code gets the folder by its arguments. A workspace someone
    edited is kept beside as maestro.code-workspace.bak before it changes.
    """
    step("editor: compile_commands.json and maestro.code-workspace")
    db = database(manager, ctx)
    clangd = find_clangd(cxx)
    print(f"database: {db / 'compile_commands.json'}")
    print(f"clangd: {clangd or 'none found (install one; the workspace uses clangd on the PATH)'}")
    text = json.dumps(workspace(manager, cxx, clangd, db), indent=2) + "\n"
    link = SOURCE / "compile_commands.json"
    target = Path(db.name) / "compile_commands.json"
    print(f"$ ln -sfn {target} {link}")
    file = SOURCE / "maestro.code-workspace"
    print(f"write {file}")
    if ctx.args.dry_run:
        return
    if link.is_symlink() or link.exists():
        link.unlink()
    link.symlink_to(target)
    if file.exists() and file.read_text() != text:
        shutil.copy2(file, file.with_name(file.name + ".bak"))
    file.write_text(text)


# ---------------------------------------------------------------------------
# --cloud: GitHub Actions builds, this machine installs


@dataclass(frozen=True)
class CloudBuild:
    """A workflow that builds and tests maestro, and its executable's artifact.

    Each uploads the executable only when every test passed (rule 5 again).
    """

    workflow: str
    artifact: str


TERMUX_ARM64 = CloudBuild("maestro-termux.yml", "maestro-termux-aarch64")
LINUX_ARM64 = CloudBuild("maestro.yml", "maestro-linux-aarch64")
LINUX_X64 = CloudBuild("maestro-x64.yml", "maestro-linux-x86_64")

# By package manager and processor. Not Alpine's: the cloud's Linux program is
# glibc's, which musl doesn't open.
CLOUD = {
    ("pkg", "arm64"): TERMUX_ARM64,
    ("apt", "arm64"): LINUX_ARM64,
    ("dnf", "arm64"): LINUX_ARM64,
    ("apt", "x64"): LINUX_X64,
    ("dnf", "x64"): LINUX_X64,
}

CLOUD_POLL = 20
"""Seconds between two looks at a run."""

CLOUD_MISSES = 15
"""Looks in a row that may fail (5 minutes without network) before giving up."""


def gh(*args: str) -> str | None:
    """A gh command's output, in the repository; None, its error shown, if it fails."""
    done = subprocess.run(["gh", *args], cwd=SOURCE, capture_output=True, text=True, check=False)
    if done.returncode == 0:
        return done.stdout
    print(f"gh {shlex.join(args)}: {done.stderr.strip()}", file=sys.stderr, flush=True)
    return None


def cloud_commit() -> tuple[str, str]:
    """The branch the cloud builds and its commit there: this checkout's branch.

    The cloud only has what was pushed, so what differs here is said.
    """
    here = ["git", "-C", SOURCE]
    branch = output([*here, "branch", "--show-current"]).strip() or "main"
    remote = output([*here, "ls-remote", "origin", f"refs/heads/{branch}"]).split()
    if not remote:
        sys.exit(f"build.py: GitHub has no branch '{branch}' (or no network): push it first")
    local = output([*here, "rev-parse", "HEAD"]).strip()
    if local != remote[0]:
        print(f"note: here is {local[:7]}, GitHub's {branch} is {remote[0][:7]}: the cloud builds GitHub's")
    if output([*here, "status", "--porcelain", "--untracked-files=no"]).strip():
        print("note: the changes not committed here are not in the cloud's build")
    return branch, remote[0]


def cloud_runs(build: CloudBuild, commit: str) -> list[dict[str, str | int]]:
    """The workflow's runs of a commit, the newest first.

    Not a pull request's: that one builds the branch merged with main.
    """
    listed = gh("run", "list", "--workflow", build.workflow, "--commit", commit,
                "--json", "databaseId,status,conclusion,event")
    if listed is None:
        sys.exit("build.py: the cloud's runs couldn't be read (gh auth login?)")
    return [run for run in json.loads(listed) if run["event"] != "pull_request"]


def has_artifact(build: CloudBuild, run: str) -> bool:
    """The run's executable is still there (GitHub drops it after 90 days)."""
    names = gh("api", f"repos/{{owner}}/{{repo}}/actions/runs/{run}/artifacts",
               "--jq", ".artifacts[] | select(.expired | not) | .name")
    return build.artifact in (names or "").splitlines()


def find_run(build: CloudBuild, commit: str) -> str | None:
    """The run to take the executable from: a good one, else one still going."""
    runs = cloud_runs(build, commit)
    for run in runs:
        if run["conclusion"] == "success" and has_artifact(build, str(run["databaseId"])):
            return str(run["databaseId"])
    return next((str(run["databaseId"]) for run in runs if run["status"] != "completed"), None)


def start_run(build: CloudBuild, branch: str, commit: str) -> str:
    """Starts the workflow on the branch and waits for its run to be listed."""
    before = {run["databaseId"] for run in cloud_runs(build, commit)}
    print(f"$ gh workflow run {build.workflow} --ref {branch}", flush=True)
    if gh("workflow", "run", build.workflow, "--ref", branch) is None:
        sys.exit("build.py: the cloud's build didn't start")
    for _ in range(20):
        time.sleep(3)
        for run in cloud_runs(build, commit):
            if run["databaseId"] not in before:
                return str(run["databaseId"])
    sys.exit("build.py: started, but its run isn't listed yet: the same line again follows it")


def follow_run(run: str) -> None:
    """Prints each step of the run as it begins; a run that fails ends the script."""
    shown: list[str] = []
    misses = 0
    while True:
        seen = gh("run", "view", run, "--json", "status,conclusion,jobs")
        misses = 0 if seen else misses + 1
        if misses >= CLOUD_MISSES:
            sys.exit("build.py: GitHub doesn't answer; the build goes on there, the same line again follows it")
        view = json.loads(seen) if seen else {"status": "", "jobs": []}
        steps = [(job["name"], s) for job in view["jobs"] for s in job["steps"]]
        for line in [f"{job}: {s['name']}" for job, s in steps if s["status"] == "in_progress"]:
            if line not in shown:
                shown.append(line)
                print(f"{time.strftime('%H:%M:%S')} {line}", flush=True)
        if view["status"] == "completed":
            if view["conclusion"] == "success":
                return
            failed = [f"{job}: {s['name']}" for job, s in steps if s["conclusion"] == "failure"]
            sys.exit(f"build.py: the cloud's build ended {view['conclusion']}"
                     f" ({', '.join(failed) or 'no step failed'}); its log: gh run view {run} --log-failed")
        time.sleep(CLOUD_POLL)


def opens(program: Path) -> bool:
    """The program starts on this system (its loader and libraries are here)."""
    try:
        return subprocess.run([program, "help"], stdout=subprocess.DEVNULL, check=False).returncode == 0
    except OSError as error:
        print(error, file=sys.stderr)
        return False


def install_program(program: Path, target: Path) -> None:
    """Puts the program in the preset's bin; the one there stays beside it as .old.

    By renames, as maestro self does: a running executable can't be written
    over ("Text file busy"), but its name can move.
    """
    target.parent.mkdir(parents=True, exist_ok=True)
    fresh = target.with_name(target.name + ".new")
    shutil.copy2(program, fresh)
    if target.exists():
        target.replace(target.with_name(target.name + ".old"))
    fresh.replace(target)


def cloud(ctx: Ctx, manager: Manager) -> None:
    """The whole of --cloud: the run, its executable, the install."""
    build = CLOUD.get((manager.name, arch()))
    if not build:
        sys.exit(f"build.py: the cloud makes no maestro for {manager.system} on {arch()}")
    if not shutil.which("gh"):
        sys.exit("build.py: --cloud needs gh (GitHub's CLI), then: gh auth login")
    folder = SOURCE / "build-cloud"
    program = folder / "maestro"
    prefix = preset_path(manager.preset, "CMAKE_INSTALL_PREFIX") or Path.home() / ".local"
    target = prefix / "bin/maestro"

    step(f"cloud: {build.workflow}")
    branch, commit = cloud_commit()
    print(f"{branch} = {commit[:7]}")
    run = find_run(build, commit)
    if ctx.args.dry_run:
        print(f"run {run}" if run else f"$ gh workflow run {build.workflow} --ref {branch}")
        print(f"$ gh run download {run or '<run>'} -n {build.artifact} -D {folder}")
        if not ctx.args.no_install:
            print(f"install {program} as {target}")
        return
    run = run or start_run(build, branch, commit)
    print(f"run {run}: gh run view {run} --web", flush=True)
    follow_run(run)

    step(f"cloud: {build.artifact}")
    program.unlink(missing_ok=True)
    if gh("run", "download", run, "-n", build.artifact, "-D", str(folder)) is None:
        sys.exit("build.py: the executable wasn't downloaded")
    # The artifact's zip drops the execute bit.
    program.chmod(0o755)
    if not opens(program):
        sys.exit(f"build.py: {program} doesn't open here: nothing installed")
    if not ctx.args.no_install:
        install_program(program, target)
    print(f"maestro: {program if ctx.args.no_install else target}")


def rawhide_note() -> str:
    """", rawhide" on Fedora Rawhide (its VERSION_ID is a number, 46)."""
    version = os_release().get("REDHAT_SUPPORT_PRODUCT_VERSION", "")
    return ", rawhide" if version == "rawhide" else ""


def report(manager: Manager, cxx: Path | None) -> None:
    """--list: what was found and what a run would do."""
    cmake = cmake_version()
    root = manager.vcpkg_root
    in_cloud = CLOUD.get((manager.name, arch()))
    rows = [
        ("system", f"{manager.system} ({manager.name})"),
        ("release", os_release().get("PRETTY_NAME", "Termux") + rawhide_note()),
        ("preset", f"{manager.preset}, tests {manager.preset}-tests"),
        ("compiler", f"{cxx} (clang {clang_version(cxx)})" if cxx else "none yet (the packages bring it)"),
        ("clangd", str(find_clangd(cxx) or "missing") if cxx else "missing"),
        ("cmake", ".".join(map(str, cmake)) if cmake else "missing"),
        ("vcpkg", f"{root} ({'ready' if (root / 'vcpkg').exists() else 'cloned' if root.exists() else 'missing'})"),
        ("triplet", triplet() if manager.linux_triplet else "the preset's (arm64-termux)"),
        ("folders", ", ".join(binary_dir(p).name for p in (f"{manager.preset}-tests", manager.preset))),
        ("--cloud", f"{in_cloud.workflow} ({in_cloud.artifact})" if in_cloud else "none for this system"),
    ]
    for name, value in rows:
        print(f"{name:>9}: {value}")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Installs what maestro needs and builds it (apt, apk, dnf or Termux's pkg).",
        epilog="Examples: ./build.py | ./build.py --list | ./build.py --no-tests -j 4 | ./build.py --cloud",
    )
    parser.add_argument("--pm", choices=sorted(MANAGERS), help="the package manager (default: detected)")
    parser.add_argument("--list", action="store_true", help="show what was found and stop")
    parser.add_argument("--dry-run", action="store_true", help="print the commands without running them")
    parser.add_argument("--no-packages", action="store_true", help="skip the system's packages")
    parser.add_argument("--no-tests", action="store_true", help="skip the tests' build and ctest")
    parser.add_argument("--no-install", action="store_true", help="build without installing")
    parser.add_argument("--reconfigure", action="store_true", help="configure the folders again")
    parser.add_argument("--ide", action="store_true",
                        help="only configure, then compile_commands.json and maestro.code-workspace")
    parser.add_argument("--cloud", action="store_true",
                        help="GitHub Actions builds and tests it; download and install the result (needs gh)")
    parser.add_argument("--no-ide", action="store_true", help="skip compile_commands.json and the workspace")
    parser.add_argument("--cxx", help="the clang++ to build with (default: clang 23, else the newest)")
    # Three jobs: Android's lmkd kills Termux when a build eats the memory
    # (the home CLAUDE.md: "build with -j 3").
    parser.add_argument("-j", "--jobs", type=int, default=3, help="parallel jobs (default: 3)")
    args = parser.parse_args()
    if args.cloud and (args.no_tests or args.ide or args.reconfigure or args.cxx):
        parser.error("--cloud is the workflow's own build, tests included: "
                     "not with --no-tests, --ide, --reconfigure or --cxx")

    manager = MANAGERS[args.pm or detect()]
    ctx = Ctx(args)
    if args.cloud and not args.list:
        cloud(ctx, manager)
        return
    if manager.needs_root and os.geteuid() != 0:
        if not shutil.which("sudo"):
            sys.exit(f"build.py: {manager.name} needs root, and there is no sudo")
        ctx.sudo = ["sudo"]
    # Alpine and arm64 Linux: vcpkg uses the system's cmake and ninja (the
    # presets set it too, but bootstrap-vcpkg.sh runs before them).
    ctx.env["VCPKG_FORCE_SYSTEM_BINARIES"] = "1"
    ctx.env["VCPKG_DISABLE_METRICS"] = "1"
    ctx.env.setdefault("DEBIAN_FRONTEND", "noninteractive")

    if args.list:
        report(manager, find_clang(manager, args.cxx))
        return

    if not args.no_packages:
        packages(ctx, manager)

    cxx = find_clang(manager, args.cxx)
    if not cxx:
        if args.dry_run:
            cxx = Path(f"clang++-{LLVM}")
        else:
            sys.exit("build.py: no clang++ found (--cxx names one)")
    version = clang_version(cxx)
    print(f"\ncompiler: {cxx} (clang {version or '?'})")
    if version and version < MIN_CLANG:
        print(f"warning: clang {version} is older than {MIN_CLANG}; maestro's C++23 may not build")
    if not args.dry_run and cmake_version() < MIN_CMAKE:
        sys.exit(f"build.py: CMake {'.'.join(map(str, MIN_CMAKE))} or newer is needed "
                 f"(found {'.'.join(map(str, cmake_version())) or 'none'})")
    # vcpkg's ports build with the same compiler (CC and CXX, as maestro.yml);
    # on Termux the triplet's toolchain names its own.
    ctx.env["CXX"] = str(cxx)
    ctx.env["CC"] = str(c_sibling(cxx))

    vcpkg(ctx, manager)
    build(ctx, manager, cxx)
    if not args.no_ide:
        ide(ctx, manager, cxx)
    step("done")
    if not args.ide:
        print(f"maestro: {binary_dir(manager.preset) / 'maestro'}")
    print("VS Code: code maestro.code-workspace")


if __name__ == "__main__":
    main()
