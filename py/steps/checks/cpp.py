"""The C++ checks and outputs of a build, file by file, kept between runs."""

from __future__ import annotations

import concurrent.futures
import json
import os
import tempfile
import threading
from pathlib import Path

from ..common import Failure, available_mb
from .job import Job
from .sources import Sources
from .tools import TOOLS

CHECK_JOBS = 3  # Files at once at most (--jobs sets it).


# Free memory per file at once: with build-max's PCH clangd peaked at 400 MB,
# clang-tidy and clang-check at 625 (playersession.cpp, 2026-10-25). Three at
# once with Gradle's daemon still up had Android's lmkd kill Termux at the
# first checks of a 30-minute build that day.
CHECK_MEMORY_MB = 700


# Left to Android: lmkd starts killing before the memory runs out.
RESERVE_MB = 500


def check_jobs() -> int:
    """Files checked at once for the free memory: 1 to CHECK_JOBS."""
    return max(1, min(CHECK_JOBS,
                      (available_mb() - RESERVE_MB) // CHECK_MEMORY_MB))


class CppChecks:
    """The C++ checks (clangd --check, clang-tidy, clang-check --analyze)
    and outputs (--ast, --ir, --asm) of one build. Each result is kept in
    <build>/lint/state.json under a key of what it depends on, and saved as
    it comes: what didn't change isn't run again, and a run killed midway
    (lmkd) keeps what was done."""

    def __init__(self, build_dir: Path, check: bool, outputs: list[str],
                 only: list[str], only_checks: bool) -> None:
        """`only` (parts of a path) narrows the outputs, and the checks too
        when `only_checks` (--check-only: nothing is installed after it)."""
        self.sources = Sources(build_dir)
        if not self.sources.entries:
            raise Failure(f"no source of {self.sources.src} in "
                          f"{self.sources.database}")
        self.check = check
        self.outputs = outputs
        self.only = only
        self.only_checks = only_checks
        self.state_path = Path(self.sources.build_dir, "lint", "state.json")
        try:
            self.state: dict[str, dict[str, object]] = json.loads(
                self.state_path.read_text())
        except (OSError, ValueError):
            self.state = {}
        self._lock = threading.Lock()

    def wanted(self, job: Job) -> bool:
        """Whether --only leaves the job in."""
        narrowed = job.output is not None or self.only_checks
        return (not (self.only and narrowed) or
                any(text in job.path for text in self.only))

    def save(self) -> None:
        """The results kept so far, written whole (a .part, then renamed)."""
        self.state_path.parent.mkdir(parents=True, exist_ok=True)
        part = self.state_path.with_name(self.state_path.name + ".part")
        part.write_text(json.dumps(self.state, indent=1, sort_keys=True))
        part.replace(self.state_path)

    def plan(self) -> tuple[dict[str, list[str]], list[tuple[str, Job, str]],
                            int]:
        """The results kept and still good, the jobs to run (name, job,
        key), and how many jobs were wanted in all."""
        work = [job for job in self.sources.jobs(self.check, self.outputs)
                if self.wanted(job)]
        results: dict[str, list[str]] = {}
        todo: list[tuple[str, Job, str]] = []
        for job in work:
            name = f"{job.kind}:{self.sources.rel(job.path)}"
            key = self.sources.key(job)
            kept = self.state.get(name)
            if (kept and kept.get("key") == key and
                    (job.output is None or os.path.exists(job.output))):
                found = kept.get("found")
                results[name] = [str(line) for line in found] if isinstance(
                    found, list) else []
            else:
                todo.append((name, job, key))
        return results, todo, len(work)

    def one(self, item: tuple[str, Job, str]) -> tuple[str, list[str]]:
        """Runs one job and keeps its result at once."""
        name, job, key = item
        with tempfile.TemporaryDirectory() as scratch:
            code, printed = TOOLS.run(job, scratch)
        # Cut short (the run stopping; or a tool killed by a signal, as the
        # group's SIGTERM can reach it before the handler marks the stop, or
        # lmkd): no result to keep, which would read "exited with -15".
        if TOOLS.stopping or code < 0:
            raise KeyboardInterrupt
        found = self.sources.findings(job.kind, code, printed)
        with self._lock:
            self.state[name] = {"key": key, "found": found}
            self.save()
        return name, found

    def run(self, jobs: int) -> int:
        """Runs what isn't kept, `jobs` files at once, and prints the
        findings; returns how many there were."""
        results, todo, wanted = self.plan()
        print(f"checks: {len(todo)} to do, {wanted - len(todo)} unchanged, "
              f"{jobs} at once ({available_mb()} MB free)", flush=True)
        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            try:
                for n, (name, found) in enumerate(pool.map(self.one, todo),
                                                  1):
                    results[name] = found
                    mark = "ok" if not found else f"{len(found)} found"
                    print(f"[{n}/{len(todo)}] {name}: {mark}", flush=True)
            except BaseException:
                # Stopped (Ctrl+C, a SIGTERM): map drops what hasn't
                # started, and the tools under way end now instead of being
                # waited for.
                TOOLS.stop()
                raise
        self.save()
        return self.report(results)

    def report(self, results: dict[str, list[str]]) -> int:
        """Prints every finding and a count per kind; returns the total."""
        total: dict[str, int] = {}
        for name in sorted(results):
            if found := results[name]:
                kind = name.split(":", 1)[0]
                total[kind] = total.get(kind, 0) + len(found)
                print(f"\n{name}:")
                for line in found:
                    print(f"  {line}")
        summary = ", ".join(f"{kind} {count}"
                            for kind, count in sorted(total.items()))
        print(f"\nchecks: {summary or 'nothing found'}")
        for kind in self.outputs:
            print(f"  {kind}: "
                  f"{Path(self.sources.build_dir, 'lint', kind, 'src')}")
        return sum(total.values())
