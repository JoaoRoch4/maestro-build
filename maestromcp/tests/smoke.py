# /// script
# requires-python = ">=3.15"
# dependencies = ["mcp>=2.3,<3"]
# ///
"""Smoke test of the real server over stdio: it starts, lists its tools and
the rules resource, and answers the tools that need neither the phone nor
the network.

Run from the repository's root: `uv run --script maestromcp/tests/smoke.py`
(`--network` also calls cloud_runs through gh)."""

from __future__ import annotations

import asyncio
import json
import sys
from pathlib import Path

from mcp import ClientSession
from mcp.client.stdio import StdioServerParameters, stdio_client

ROOT = Path(__file__).resolve().parents[2]
EXPECTED = {"status", "phone_status", "run_log", "run_stop", "self_build",
            "self_build_status", "cloud_runs", "cloud_run", "cloud_dispatch",
            "diagnose", "notify"}


def text_of(result: object) -> str:
    """A tool result's text."""
    content = getattr(result, "content", [])
    return "".join(getattr(part, "text", "") for part in content)


async def main(network: bool) -> int:
    params = StdioServerParameters(
        command="uv", args=["run", "--quiet", "--script",
                            "maestromcp/server.py"], cwd=ROOT)
    async with stdio_client(params) as (read, write):
        async with ClientSession(read, write) as session:
            await session.initialize()
            tools = {tool.name for tool in (await session.list_tools()).tools}
            missing = EXPECTED - tools
            print("tools:", len(tools), "missing:", sorted(missing) or "none")
            if missing:
                return 1
            rules = await session.read_resource("maestro-standalone://rules")
            body = getattr(rules.contents[0], "text", "")
            print("rules:", len(body), "chars")
            if "&&" not in body:
                return 1
            found = await session.call_tool(
                "diagnose", {"text": "error: no member named 'clock_cast'"})
            print("diagnose:", text_of(found)[:160])
            if "libc++" not in text_of(found):
                return 1
            state = await session.call_tool("status", {})
            print("status:", text_of(state)[:300])
            refused = await session.call_tool(
                "self_build", {"install": True, "test": False})
            print("self_build refused:", refused.is_error,
                  text_of(refused)[:120])
            if not refused.is_error:
                return 1
            if network:
                runs = await session.call_tool("cloud_runs", {"limit": 2})
                print("cloud_runs:", json.dumps(text_of(runs))[:300])
    return 0


if __name__ == "__main__":
    sys.exit(asyncio.run(main("--network" in sys.argv)))
