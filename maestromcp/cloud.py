"""maestro.yml on GitHub Actions through gh: the only cloud build maestro
has. PRs don't run it (CLAUDE.md): dispatch it on the branch before saying
a PR is green."""

from __future__ import annotations

import json
import re
from typing import Any, cast

from .repo import BuildError, need, strip_ansi

WORKFLOW = "maestro.yml"
RUN_FIELDS = ("databaseId,displayTitle,event,status,conclusion,headBranch,"
              "headSha,createdAt,updatedAt,url")
LOG_SIGNS = re.compile(
    r"error:|FAILED|Failed|undefined symbol|undefined reference|"
    r"No space left|##\[error\]|tests? failed|CMake Error")
# gh's --log-failed prefix: job, step, then the runner's timestamp.
PREFIX = re.compile(r"^[^\t]*\t[^\t]*\t\S+Z ")
NOISE = re.compile(r"Performing Test|Looking for")
BRANCH = re.compile(r"^[A-Za-z0-9._/-]+$")


def gh_json(args: list[str], timeout: float = 60) -> Any:
    """A gh command's JSON output."""
    return json.loads(need(["gh", *args], timeout) or "null")


def runs(branch: str | None = None, limit: int = 8) -> list[dict[str, Any]]:
    """maestro.yml's newest runs, optionally of one branch."""
    args = ["run", "list", "--workflow", WORKFLOW, "--limit",
            str(max(1, min(limit, 50))), "--json", RUN_FIELDS]
    if branch:
        args += ["--branch", branch]
    return cast(list[dict[str, Any]], gh_json(args))


def signs(log: str, limit: int = 80) -> list[str]:
    """The lines of a failed log that say what broke."""
    found = [PREFIX.sub("", strip_ansi(line)) for line in log.splitlines()
             if LOG_SIGNS.search(line) and not NOISE.search(line)]
    return found[-limit:]


def run_detail(run_id: int) -> dict[str, Any]:
    """One run: its jobs and steps, and for a failure the lines that say
    why."""
    detail = cast(dict[str, Any], gh_json(
        ["run", "view", str(run_id), "--json",
         RUN_FIELDS + ",jobs"]))
    jobs = cast(list[dict[str, Any]], detail.pop("jobs", []))
    detail["jobs"] = [{"name": job.get("name"),
                       "conclusion": job.get("conclusion"),
                       "failed_steps": [step.get("name") for step in
                                        job.get("steps", [])
                                        if step.get("conclusion") == "failure"]}
                      for job in jobs]
    if detail.get("conclusion") == "failure":
        log = need(["gh", "run", "view", str(run_id), "--log-failed"], 120)
        detail["failure_lines"] = signs(log)
    return detail


def dispatch(branch: str) -> str:
    """maestro.yml on branch (spends Actions minutes)."""
    if not BRANCH.match(branch):
        raise BuildError(f"not a branch name: {branch!r}")
    need(["gh", "workflow", "run", WORKFLOW, "--ref", branch])
    return (f"maestro.yml dispatched on {branch}; cloud_runs with this "
            "branch shows it in a few seconds")
