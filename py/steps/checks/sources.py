"""The project's own sources in a build's compile database: what to check,
what each result depends on, and what a tool's output says."""

from __future__ import annotations

import hashlib
import json
import os
import re
from pathlib import Path

from ..common import TERMUX_HOME
from .job import OUTPUTS, CompileCommand, Job

SOURCES = (".c", ".cc", ".cpp", ".cxx")


HEADERS = (".h", ".hh", ".hpp")


INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)


# clangd --check: "E[12:34:56.789] [unused-includes] Line 23: …", and
# IncludeCleaner's "Failed to get an entry".
CLANGD_FINDING = re.compile(r"^E\[[^\]]*\] (\[[^\]]+\] Line \d+:.*|.*Failed to "
                            r"get an entry.*)$", re.M)


# clang-tidy and the analyzer: "path:line:col: warning: … [check]".
COMPILER_FINDING = re.compile(r"^(\S+?:\d+:\d+: (?:warning|error): .*)$", re.M)


# The compiler CMake found for a build, in its CMakeCXXCompiler.cmake.
COMPILER_VERSION = re.compile(
    r'^set\(CMAKE_CXX_COMPILER_VERSION "(\d+)\.', re.M)


class Sources:
    """The project's own sources in a build's compile database."""

    def __init__(self, build_dir: Path) -> None:
        # Real paths: a build configured through another way to this folder
        # (Termux's ~/fedora link to the rootfs) names its files by that one.
        self.build_dir = os.path.realpath(build_dir)
        self.source_dir = os.path.realpath(Path.cwd())
        self.src = os.path.join(self.source_dir, "src") + os.sep
        # clangd's database when the build made it: CMake's, plus each unity
        # block's members under their block's command (CMake lists only the
        # blocks; cmake/clangd_database.py). With every source in a block
        # (2026-11-20), CMake's alone would leave nothing of src/ to check.
        clangd = os.path.join(self.build_dir, "clangd")
        self.clangd_dir = (clangd if os.path.exists(
            os.path.join(clangd, "compile_commands.json")) else self.build_dir)
        self.database = os.path.join(self.clangd_dir, "compile_commands.json")
        with open(self.database, encoding="utf-8") as f:
            entries: list[dict[str, str]] = json.load(f)
        self.entries: dict[str, dict[str, str]] = {}
        for entry in entries:
            path = os.path.realpath(os.path.join(entry["directory"],
                                                 entry["file"]))
            if path.startswith(self.src) and path.endswith(SOURCES):
                self.entries[path] = entry
        self.headers = sorted(
            os.path.join(root, name)
            for root, _, names in os.walk(self.src)
            for name in names if name.endswith(HEADERS))
        self.configs = [os.path.join(self.source_dir, name)
                        for name in (".clang-tidy", ".clangd")] + [self.database]
        self._includes: dict[str, list[str]] = {}
        self.llvm_bin = self._llvm_bin()

    def _llvm_bin(self) -> str | None:
        """The folder of the clang tools of the build's own compiler, when
        Termux keeps that LLVM beside its own (~/llvm-<major>): the android
        presets compile with the NDK's clang swapped for ~/llvm-22's
        (2026-11-29), and Termux's clang-check 21 can't read the PCH of a
        clang 22 ("uses a newer format", 2026-12-03). None, and so the
        tools on PATH, where there is no such folder: the termux presets
        (Termux's clang), the PC, and once Termux ships that LLVM itself."""
        made = sorted(Path(self.build_dir, "CMakeFiles").glob(
            "*/CMakeCXXCompiler.cmake"), key=lambda path: path.stat().st_mtime)
        if not made:
            return None
        version = COMPILER_VERSION.search(made[-1].read_text(errors="replace"))
        if version is None:
            return None
        folder = os.path.join(TERMUX_HOME, f"llvm-{version.group(1)}", "bin")
        return folder if os.path.isdir(folder) else None

    def tool(self, name: str) -> str:
        """A clang tool (clangd, clang-tidy, clang-check) by the build's
        compiler: llvm_bin's, or PATH's."""
        return os.path.join(self.llvm_bin, name) if self.llvm_bin else name

    def rel(self, path: str) -> str:
        return os.path.relpath(path, self.source_dir)

    def includes(self, path: str, seen: set[str] | None = None) -> set[str]:
        """The project headers path includes, followed through theirs."""
        seen = set() if seen is None else seen
        if path not in self._includes:
            try:
                text = Path(path).read_text(errors="replace")
            except OSError:
                text = ""
            found: list[str] = []
            for name in INCLUDE.findall(text):
                for base in (os.path.dirname(path), self.src):
                    candidate = os.path.normpath(os.path.join(base, name))
                    if os.path.exists(candidate):
                        found.append(candidate)
                        break
            self._includes[path] = found
        for header in self._includes[path]:
            if header not in seen:
                seen.add(header)
                self.includes(header, seen)
        return seen

    def key(self, job: Job) -> str:
        """What a result depends on, as one hash."""
        inputs = [job.path, *sorted(self.includes(job.path)), *self.configs]
        digest = hashlib.sha1(json.dumps(job.command).encode())
        for item in inputs:
            try:
                digest.update(f"{item}:{os.path.getmtime(item)}".encode())
            except OSError:
                digest.update(f"{item}:-".encode())
        return digest.hexdigest()

    def jobs(self, check: bool, outputs: list[str]) -> list[Job]:
        """Every check (when `check`) and output asked, file by file."""
        lint_dir = os.path.join(self.build_dir, "lint")
        work: list[Job] = []
        for path in sorted(self.entries):
            entry = self.entries[path]
            directory = entry["directory"]
            if check:
                work += [
                    Job("clangd", path,
                        [self.tool("clangd"), f"--check={path}",
                         "--check-locations=false",
                         f"--compile-commands-dir={self.clangd_dir}"],
                        directory, None),
                    # Without clang-analyzer-*: clang-check --analyze below
                    # runs that analyzer, and ignores NOLINT, which hid one
                    # finding from clang-tidy (2026-10-25); twice cost about
                    # a third of the checks' time.
                    Job("clang-tidy", path,
                        [self.tool("clang-tidy"), "--quiet",
                         "--checks=-clang-analyzer-*",
                         "-p", self.clangd_dir, path],
                        directory, None),
                    # The analyzer's report as text: no .plist files.
                    Job("clang-check", path,
                        [self.tool("clang-check"), "--analyze", "-p",
                         self.clangd_dir,
                         "--extra-arg=-Xclang",
                         "--extra-arg=-analyzer-output=text", path],
                        None, None),
                ]
            compile_args = CompileCommand(entry).without_output()
            commands = {
                "ast": [self.tool("clang-check"), "--ast-dump", "-p",
                        self.clangd_dir,
                        "--extra-arg=-fno-color-diagnostics", path],
                "ir": [*compile_args, "-S", "-emit-llvm", "-o", "-"],
                "asm": [*compile_args, "-S", "-fno-lto", "-o", "-"],
            }
            for kind in outputs:
                out = os.path.join(lint_dir, kind,
                                   self.rel(path) + OUTPUTS[kind])
                work.append(Job(kind, path, commands[kind], directory, out))
        if check:
            work += [Job("clangd", path,
                         [self.tool("clangd"), f"--check={path}",
                          "--check-locations=false",
                          f"--compile-commands-dir={self.clangd_dir}"],
                         self.source_dir, None)
                     for path in self.headers]
        return work

    def findings(self, kind: str, code: int, printed: str) -> list[str]:
        """What a job found, as lines; [] when it found nothing."""
        if kind == "clangd":
            found = [m.group(1) for m in CLANGD_FINDING.finditer(printed)]
        elif kind in ("clang-tidy", "clang-check"):
            # Only the project's own files: Qt's headers are not ours to fix.
            found = [line for line in COMPILER_FINDING.findall(printed)
                     if os.path.abspath(line.split(":", 1)[0]).startswith(
                         self.src) or not line.startswith("/")]
        else:  # ast, ir, asm: an output, made or not.
            return [] if code == 0 else [f"{kind} failed:\n{printed.strip()}"]
        if code != 0 and not found:
            found = [f"{kind} exited with {code}"]
        return found
