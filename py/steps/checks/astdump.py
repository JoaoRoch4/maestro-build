"""clang's AST dump made readable: the file's own declarations only."""

from __future__ import annotations

import os
import re
from typing import IO

# A location clang prints with its file: "/path/to/x.h:12:3", "<built-in>:1:1".
LOCATION = re.compile(r"(<built-in>|<scratch space>|/[^:<>,\s]+):\d+:\d+")


# A node's address ("0xb400007bf8332b90"), and the "prev"/"parent" ones.
ADDRESS = re.compile(r" (?:(?:prev|parent) )?0x[0-9a-f]+")


class AstDump:
    """Keeps, out of `clang-check --ast-dump`, the top-level declarations of
    the source and its own header (x.cpp and x.h), whole, without node
    addresses and with the project's paths relative to its root (2026-10-25,
    the user: "parece que tá gerando AST em apenas arquivos Qt e não em
    formato legível"). With the build's PCH and the moc file included at the
    end of each source, the raw dump was megabytes of Q_OBJECT's expansion,
    Qt's headers and moc's code around a few of the file's own lines.

    clang prints a location's file only when it differs from the last one
    printed, so the file a node is in comes from reading the dump in order.
    """

    def __init__(self, source: str, root: str) -> None:
        self.source = source
        self.root = os.path.realpath(root) + os.sep
        stem = os.path.splitext(os.path.realpath(source))[0]
        self.own = {stem + ext for ext in (".cpp", ".cc", ".cxx", ".c", ".h",
                                           ".hpp", ".hh")}
        self._real: dict[str, str] = {}

    def real(self, path: str) -> str:
        """path with its links resolved (the build may name files through
        Termux's ~/fedora link to the rootfs); cached, the dump repeats them."""
        if path not in self._real:
            self._real[path] = (os.path.realpath(path) if path.startswith("/")
                                else path)
        return self._real[path]

    def short(self, path: str) -> str:
        """The project's files from its root, others by their last two parts
        (QtCore/qobject.h, v1/vector)."""
        real = self.real(path)
        if real.startswith(self.root):
            return real[len(self.root):]
        if not path.startswith("/"):
            return path
        return "/".join(path.split("/")[-2:])

    def tidy(self, line: str) -> str:
        line = ADDRESS.sub("", line)
        return LOCATION.sub(
            lambda m: m.group(0).replace(m.group(1), self.short(m.group(1)), 1),
            line)

    @staticmethod
    def where(line: str, current: str) -> str:
        """The file a node's line is in: the first location's, unless that is
        only a line or column of the last file printed (current); "" when it
        has none (clang's built-in declarations)."""
        if "<invalid sloc>" in line.split(">", 1)[0]:
            return ""
        found = LOCATION.search(line)
        if found and not re.search(r"<(?:line|col):", line[:found.start()]):
            return found.group(1)
        return current

    def filter(self, dump: IO[str], out: IO[str]) -> int:
        """Writes the readable dump; returns how many declarations it kept."""
        current = ""
        keeping = False
        kept = 0
        out.write(f"# The AST of {self.short(self.source)}: its own "
                  "declarations (Qt's, the standard library's and moc's left "
                  "out)\n")
        dropping = False  # A member from someone else's file (Q_OBJECT's).
        for line in dump:
            top = line.startswith(("|-", "`-"))
            member = line[:2] in ("| ", "  ") and line[2:4] in ("|-", "`-")
            where = self.where(line, current) if top or member else ""
            if top:
                keeping = where != "" and self.real(where) in self.own
                dropping = False
                if keeping:
                    kept += 1
                    out.write("\n")
            elif member and keeping:
                # Q_OBJECT's members are written in Qt's qtmetamacros.h.
                dropping = where != "" and self.real(where) not in self.own
            for found in LOCATION.finditer(line):
                current = found.group(1)
            if keeping and not dropping:
                out.write(self.tidy(line))
        return kept
