"""--cloud: GitHub Actions builds the APK, or the app for Termux:X11; its run
followed and its log kept."""

from __future__ import annotations

import json
import re
import shutil
import tarfile
import time
from typing import Any

from .common import Failure, capture, step, stream
from .runlog import LOGS
from .targets import (
    CLOUD_DEBUG, CLOUD_RELDEBUG, Target, artifact, artifact_file,
)


# gh run watch, piped, prints the whole table again at every refresh; a
# step's line is "  <mark> <name>": ✓ done, X failed, * running or waiting.
WATCH_STEP = re.compile(r"^ {2}(\S) (.+)$")


WATCH_SKIP = ("Refreshing run status", "Triggered via")


def run_title(target: Target) -> str | None:
    """The title a target's workflow gives its run (the run-name):
    build-termux.yml's always ("Build Termux (max)"), build-apk.yml's for a
    debuggable variant ("Build APK (debug)"); a release APK's run keeps
    GitHub's own (the commit's message, or the workflow's): None."""
    if target.is_termux:
        return f"Build Termux ({target.cloud})"
    return None if target.cloud == "release" else f"Build APK ({target.cloud})"


# Every debuggable variant's title: a release run has none of them.
DEBUG_TITLES = {run_title(target) for target in (CLOUD_DEBUG, CLOUD_RELDEBUG)}


class CloudBuild:
    """--cloud: the APK of the commit on GitHub's main, built by GitHub
    Actions, its run followed and its log kept; the phone signs it. With
    --all the debuggable APKs too, each from a run of its own (the input
    variant)."""

    @staticmethod
    def git_out(*args: str) -> str:
        """A git command's output in the project, stripped ("" on failure)."""
        code, out = capture(["git", *args], timeout=120)
        return out.strip() if code == 0 else ""

    @staticmethod
    def label(target: Target) -> str:
        """The steps' names: cloud, cloud (debug), cloud (termux, max)."""
        variant = "" if target.cloud == "release" else target.cloud
        parts = [part for part in ("termux" if target.is_termux else "",
                                   variant) if part]
        return f"cloud ({', '.join(parts)})" if parts else "cloud"

    @staticmethod
    def runs_of(target: Target,
                runs: list[dict[str, Any]]) -> list[dict[str, Any]]:
        """The runs that build target's APK: a debuggable one's by their
        title (run_title), the app's all the others."""
        title = run_title(target)
        if title is None:
            return [run for run in runs
                    if run.get("displayTitle") not in DEBUG_TITLES]
        return [run for run in runs if run.get("displayTitle") == title]

    @staticmethod
    def dispatch_inputs(target: Target) -> list[str]:
        """gh workflow run's inputs for a new run of target (build-apk.yml's
        release needs none: its push starts one too)."""
        if target.cloud == "release" and not target.is_termux:
            return []
        return ["-f", f"variant={target.cloud}"]

    @classmethod
    def build(cls, targets: list[Target]) -> None:
        """Each target's build of the commit on GitHub's main, by GitHub
        Actions (its workflow): every run found or started first, so they
        build at once, then each watched to its end and its artifact
        downloaded: an APK where unsigned_apk looks (the phone signs it), or
        the Termux executable into its build dir. Runs in the front, in
        the container or in Termux: both have gh, logged in."""
        if shutil.which("gh") is None:
            raise Failure("--cloud needs gh (GitHub's CLI), logged in")
        remote = cls.commit()
        found = [(target, cls.run(target, remote)) for target in targets]
        for target, run_id in found:
            cls.finish(target, run_id, remote)

    @classmethod
    def commit(cls) -> str:
        """GitHub's main, which the cloud builds."""
        with step("cloud: the commit"):
            capture(["git", "fetch", "-q", "origin"], timeout=120)
            remote = cls.git_out("rev-parse", "origin/main")
            local = cls.git_out("rev-parse", "HEAD")
            if not remote:
                raise Failure("no origin/main: is the remote there?")
            if local != remote:
                print(f"(GitHub's main is {remote[:7]}, here HEAD is {local[:7]}: "
                      "the cloud builds GitHub's; push to build yours)")
            if cls.git_out("status", "--porcelain", "--untracked-files=no"):
                print("(uncommitted changes here are not in the cloud build)")
            print(f"main = {remote[:7]} "
                  f"{cls.git_out('log', '-1', '--format=%s', remote)}")
        return remote

    @classmethod
    def run(cls, target: Target, remote: str) -> str:
        """The run building target's APK of commit remote: one running or
        done well, else one started now. Its id."""

        def runs() -> list[dict[str, Any]]:
            _, out = capture(["gh", "run", "list", "--workflow",
                              target.workflow,
                              "--commit", remote, "--limit", "10", "--json",
                              "databaseId,status,conclusion,displayTitle"],
                             timeout=60)
            try:
                return cls.runs_of(target, json.loads(out or "[]"))
            except ValueError:
                return []

        with step(f"{cls.label(target)}: the run"):
            found = [run for run in runs()
                     if run.get("conclusion") in ("", None, "success")]
            if not found:
                # None yet (the push's paths had no app file, or nothing
                # asked for the debuggable APK), or only failed or cancelled
                # ones: a new one.
                code, out = capture(["gh", "workflow", "run",
                                     target.workflow,
                                     "--ref", "main",
                                     *cls.dispatch_inputs(target)],
                                    timeout=60)
                if code != 0:
                    raise Failure(f"gh workflow run failed: {out.strip()}")
                for _ in range(30):  # It takes a few seconds to be listed.
                    time.sleep(3)
                    found = [run for run in runs()
                             if run.get("conclusion") in ("", None)]
                    if found:
                        break
                if not found:
                    raise Failure("the new run didn't show up; see "
                                  f"`gh run list --workflow {target.workflow}`")
            run_id = str(found[0]["databaseId"])
            print(f"run {run_id} ({found[0].get('status')})")
        return run_id

    @classmethod
    def finish(cls, target: Target, run_id: str, remote: str) -> None:
        """The run watched to its end, its log kept, its APK downloaded,
        with the version of the commit it built (remote's VERSION) beside
        it, for maestro's copy in ready-apk/ (src/readyapk.cpp)."""
        label = cls.label(target)
        with step(f"{label}: the build"):
            watched = cls.watch(run_id)
            cls.log(run_id, failed=watched != 0)
            if watched != 0:
                raise Failure(f"the cloud build failed (above; the whole log in "
                              f"{LOGS}/cloud-{run_id}.log)")
        with step(f"{label}: download"):
            file = artifact_file(target)
            folder = file.parent
            shutil.rmtree(folder, ignore_errors=True)
            folder.mkdir(parents=True)
            name = artifact(target)
            if capture(["gh", "run", "download", run_id, "--name", name,
                        "--dir", str(folder)], timeout=600)[0] != 0:
                raise Failure(f"couldn't download {name} of run {run_id}")
            if not file.exists():
                raise Failure(f"no {file.name} in the artifact")
            if version := cls.git_out("show", f"{remote}:VERSION"):
                (target.build_dir / "VERSION").write_text(
                    version.strip() + "\n", encoding="utf-8")
            size_mb = file.stat().st_size / 1e6
            if target.is_termux:
                # The executable alone (build.sh): where run-termux.sh looks.
                with tarfile.open(file) as archive:
                    archive.extractall(folder, filter="data")
                print(f"{folder}/MediaPlayerApp ({size_mb:.1f} MB packed)")
            else:
                state = "debug key" if target.debuggable else "unsigned"
                print(f"{file} ({size_mb:.1f} MB, {state})")

    @staticmethod
    def watch(run_id: str, interval: int = 15) -> int:
        """Follows the run to its end, printing only what changed: each step as
        it ends, with the time and how long it took, so the terminal and the
        run's log get a timeline, not the table over and over. Returns gh's
        exit code (not 0 when the run failed)."""
        marks: dict[str, str] = {}
        seen: set[str] = set()
        started = {"at": time.monotonic()}

        def show(line: str) -> bool:
            text = line.rstrip("\n")
            if match := WATCH_STEP.match(text):
                mark, name = match.groups()
                if marks.get(name) == mark:
                    return False
                marks[name] = mark
                if mark == "*":  # Running or waiting: the end is what counts.
                    return False
                now = time.monotonic()
                took = now - started["at"]
                started["at"] = now
                print(f"{time.strftime('%H:%M:%S')} {mark} {name} ({took:.0f} s)",
                      flush=True)
                return False
            if not text.strip() or text.startswith(WATCH_SKIP) or text in seen:
                return False
            seen.add(text)
            return True

        print(f"(every {interval} s, each step as it ends)", flush=True)
        return stream(["gh", "run", "watch", run_id, "--exit-status",
                       "--interval", str(interval)], show=show)[0]

    @staticmethod
    def log(run_id: str, failed: bool, tail: int = 60) -> None:
        """The run's whole log, as GitHub's site shows it (each line as
        "job<TAB>step<TAB>time text"), into logs/cloud-<run>.log; on a failure
        the end of the failed steps' too. GitHub hands logs out only once a job
        is over: while it runs, the site streams them, the API doesn't."""
        LOGS.mkdir(exist_ok=True)
        path = LOGS / f"cloud-{run_id}.log"
        code, out = capture(["gh", "run", "view", run_id, "--log"], timeout=300)
        if code == 0:
            path.write_text(out)
            print(f"the cloud's log: {path} ({len(out.splitlines())} lines)")
        else:
            print(f"no log for run {run_id} yet: {out.strip()[:200]}")
        if failed:
            _, out = capture(["gh", "run", "view", run_id, "--log-failed"],
                             timeout=300)
            print(f"\n==> the failed steps (their last {tail} lines)")
            for line in out.splitlines()[-tail:]:
                print(f"  {line}")
