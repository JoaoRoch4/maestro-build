# /// script
# requires-python = ">=3.15"
# dependencies = ["mcp>=2.3,<3", "pyyaml>=6"]
# ///
"""maestro's MCP server without the program (stdio): run with
`uv run --script maestromcp/server.py` from the repository's root; the
`.mcp.json` does it. Shaped like OwlView's buildmcp (the user, 2026-12-05:
"faz igual no owlview … um sem o programa").

It reads what maestro leaves on disk (maestro.yaml, the project's
logs/buildApk-*.log and .pid), builds maestro itself natively, and follows
maestro.yml on GitHub: it works when maestro is missing, broken or out of
date. `maestro mcp`, the program's own server, drives builds."""

from __future__ import annotations

import sys
from pathlib import Path
from typing import Any, cast

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from mcp.server.mcpserver import MCPServer  # noqa: E402
from mcp.server.mcpserver.exceptions import ToolError  # noqa: E402
from mcp.types import ToolAnnotations  # noqa: E402

from maestromcp import cloud, phone, project, rules, selfbuild  # noqa: E402
from maestromcp.repo import BuildError  # noqa: E402

INSTRUCTIONS = """\
maestro (JoaoRoch4/maestro-build) without the program: the project's runs
read from disk, maestro itself built natively in Termux, and maestro.yml on
GitHub. The program's own server (`maestro mcp`) starts project builds.
CLAUDE.md's hard rules apply to every call (resource maestro-standalone://
rules); the ones that matter most here:
- The real build is native Termux (clang 23 + libc++). A build in the proot
  or a cloud session proves nothing about the phone; never say it compiled
  there without a green self_build. maestro.yml (Ubuntu arm64, the preset
  fedora: glibc, libstdc++) proves the Linux build and makes its .elf.
- One heavy job at a time, none when the phone is hot (phone_status).
- Stuck twice, or the fix needs something outside the ask (workflow,
  triplet, compiler, another repo): stop and ask the user.
- No new platform, dependency or toolchain without asking; the cloud's
  caches are never deleted.
- main only with a green native build of the exact commit, its tests
  included (self_build; the user, 2026-12-06: "nativa"). maestro.yml runs
  after the push and proves the Linux build only; PRs don't run it, so
  dispatch it on the branch before calling a PR green.
"""

mcp = MCPServer("maestro-standalone", instructions=INSTRUCTIONS,
                version="0.1.0")

LOCAL_READ = ToolAnnotations(read_only_hint=True, open_world_hint=False)
READ = ToolAnnotations(read_only_hint=True, open_world_hint=True)
SPEND = ToolAnnotations(read_only_hint=False, destructive_hint=False,
                        idempotent_hint=False, open_world_hint=True)
STOP = ToolAnnotations(read_only_hint=False, destructive_hint=True,
                       open_world_hint=False)


def failed(error: BuildError) -> ToolError:
    """A refusal or failure as the tool's error."""
    return ToolError(str(error).strip("'\""))


@mcp.tool(annotations=LOCAL_READ)
def status() -> dict[str, object]:
    """Where things stand: the remembered project (maestro.yaml) and its
    last build's words, the live runs, the newest run log, and whether the
    installed maestro is older than src/."""
    answer: dict[str, object] = {"maestro": rules.binary_state()}
    try:
        file, config = project.load_config()
        folder = project.project()
    except BuildError as error:
        return answer | {"project": None, "problem": str(error)}
    log = project.newest_log(folder)
    return answer | {
        "config": str(file) if file else None, "project": str(folder),
        "last_build": config.get("last"),
        "live_runs": [{"pid": run.pid, "log": str(run.log)}
                      for run in project.live_runs(folder)],
        "newest_log": str(log) if log else None}


@mcp.tool(annotations=LOCAL_READ)
def phone_status() -> dict[str, object]:
    """The phone now: adb device, Android thermal status (2+ is hot), skin
    and battery temperature, free memory, and whether a heavy build may
    start."""
    return phone.state().as_dict()


@mcp.tool(annotations=LOCAL_READ)
def run_log(offset: int = 0, lines: int = 60) -> dict[str, object]:
    """The project's newest run log (`maestro tail` without a terminal):
    its last `lines` from byte `offset` on, and next_offset for the next
    call, which then returns only what came since. Also the known failures
    the lines show."""
    try:
        folder = project.project()
    except BuildError as error:
        raise failed(error) from error
    log = project.newest_log(folder)
    if log is None:
        raise ToolError(f"no run log in {folder / project.LOGS} yet")
    read = project.read_log(log, offset, lines)
    text = "\n".join(cast(list[str], read["lines"]))
    return read | {"running": any(run.log == log for run in
                                  project.live_runs(folder)),
                   "known_failures": rules.diagnose(text)}


@mcp.tool(annotations=STOP)
def run_stop() -> str:
    """Stop the project's newest live run (`maestro stop`): SIGTERM to its
    worker's process group; the worker undoes its boost as it goes."""
    try:
        return project.stop(project.project())
    except BuildError as error:
        raise failed(error) from error


@mcp.tool(annotations=SPEND)
def self_build(configure: bool = False, test: bool = True,
               install: bool = True, label: str | None = None,
               ignore_heat: bool = False) -> dict[str, object]:
    """Build maestro itself, natively in Termux, in the background: the
    tests' own build (build-termux-tests) and ctest, then the program's
    (build-termux) and its install, always chained with &&. Each folder is
    configured when it has no cache; configure: always (after presets or
    vcpkg.json change). label: only that ctest label (no install then). Refuses off the phone, while another heavy job
    runs, or when the phone is hot (ignore_heat only on the user's word)."""
    try:
        return selfbuild.start(configure, test, install, label, ignore_heat)
    except BuildError as error:
        raise failed(error) from error


@mcp.tool(annotations=LOCAL_READ)
def self_build_status(offset: int = 0, lines: int = 60) -> dict[str, object]:
    """The newest self_build: running, or its exit code; its log from
    `offset` (next_offset for the next call) and the known failures."""
    read = selfbuild.status(offset, lines)
    text = "\n".join(cast(list[str], read.get("lines", [])))
    return read | {"known_failures": rules.diagnose(text)}


@mcp.tool(annotations=READ)
def cloud_runs(branch: str | None = None, limit: int = 8) -> list[dict[str, Any]]:
    """maestro.yml's newest runs on GitHub, optionally of one branch."""
    try:
        return cloud.runs(branch, limit)
    except BuildError as error:
        raise failed(error) from error


@mcp.tool(annotations=READ)
def cloud_run(run_id: int) -> dict[str, Any]:
    """One maestro.yml run: jobs, failed steps, and for a failure the log
    lines that say why plus the known failures they match."""
    try:
        detail = cloud.run_detail(run_id)
    except BuildError as error:
        raise failed(error) from error
    lines = cast(list[str], detail.get("failure_lines") or [])
    return detail | {"known_failures": rules.diagnose("\n".join(lines))}


@mcp.tool(annotations=SPEND)
def cloud_dispatch(branch: str) -> str:
    """Run maestro.yml on a branch (spends Actions minutes): how a PR proves
    it builds, since PRs don't trigger it."""
    try:
        return cloud.dispatch(branch)
    except BuildError as error:
        raise failed(error) from error


@mcp.tool(annotations=LOCAL_READ)
def diagnose(text: str) -> list[dict[str, str]]:
    """A build log or error against the failures CLAUDE.md knows (libc++'s
    __int128 and clock_cast, the cloud's qsort_r, Android's libc++)."""
    return rules.diagnose(text)


@mcp.tool(annotations=ToolAnnotations(read_only_hint=False,
                                      destructive_hint=False,
                                      open_world_hint=False))
def notify(text: str) -> str:
    """A Termux notification to the user (one id: each replaces the last)."""
    return phone.notify(text)


@mcp.resource("maestro-standalone://rules", mime_type="text/markdown")
def hard_rules() -> str:
    """CLAUDE.md's hard rules, read now."""
    return rules.hard_rules()


if __name__ == "__main__":
    mcp.run("stdio")
