"""What CLAUDE.md says, read at run time: the hard rules for the server's
instructions and resource, and the errors only libc++ gives, matched
against a build log. Editing CLAUDE.md changes the server without changing
a line of it."""

from __future__ import annotations

import re
from pathlib import Path

from .repo import ROOT

CLAUDE_MD = ROOT / "CLAUDE.md"
# Known failures: a log pattern and the CLAUDE.md heading that explains it.
KNOWN = (
    (re.compile(r"__int128|to_string.*ambiguous|call to 'to_string' is "
                r"ambiguous"),
     "file_time_type's rep is __int128 on libc++: duration_cast to "
     "nanoseconds before std::to_string/std::format",
     "Erros que só a libc++ dá"),
    (re.compile(r"clock_cast"),
     "libc++ has no std::chrono::clock_cast: use "
     "fs::file_time_type::clock::to_sys(...)",
     "Erros que só a libc++ dá"),
    (re.compile(r"undefined symbol: qsort_r"),
     "the cloud's termux-docker Bionic is Android 9, the triplet API 36: "
     "don't fix or change the cloud's platform unasked",
     "A nuvem"),
    (re.compile(r"cannot locate symbol|CANNOT LINK EXECUTABLE"),
     "a Termux binary loading Android's older libc++: run vcpkg-built tools "
     "through `native`, not with a hand-made LD_LIBRARY_PATH",
     "Compilar e testar"),
)


def section(heading: str, text: str | None = None) -> str:
    """The body of CLAUDE.md's first `## heading…` (any level; the title may
    go on after it, as in "A nuvem (`maestro.yml`)"), up to the next
    heading of the same or a higher level; empty if missing."""
    text = CLAUDE_MD.read_text(encoding="utf-8") if text is None else text
    match = re.search(rf"^(#+) {re.escape(heading)}\b.*$", text, re.M)
    if not match:
        return ""
    level = len(match.group(1))
    rest = text[match.end():]
    end = re.search(rf"^#{{1,{level}}} ", rest, re.M)
    return rest[:end.start() if end else len(rest)].strip()


def hard_rules() -> str:
    """CLAUDE.md's hard rules, as they are now."""
    return section("Regras duras") or "(CLAUDE.md has no 'Regras duras')"


def diagnose(log: str) -> list[dict[str, str]]:
    """The known failures a log shows, with the line that matched."""
    found: list[dict[str, str]] = []
    for pattern, fix, where in KNOWN:
        for line in log.splitlines():
            if pattern.search(line):
                found.append({"line": line.strip()[:300], "fix": fix,
                              "claude_md": where})
                break
    return found


def binary_state(source: Path = ROOT / "src") -> dict[str, object]:
    """Where an installed maestro is, and whether src/ changed after it
    (then `self_build` makes a new one)."""
    candidates = [Path.home() / ".local/bin/maestro",
                  Path("/data/data/com.termux/files/home/.local/bin/maestro")]
    installed = next((p for p in candidates if p.is_file()), None)
    newest = max((p.stat().st_mtime for p in source.rglob("*")
                  if p.is_file() and "node_modules" not in p.parts),
                 default=0.0)
    return {"installed": str(installed) if installed else None,
            "older_than_sources": (installed.stat().st_mtime < newest
                                   if installed else None)}
