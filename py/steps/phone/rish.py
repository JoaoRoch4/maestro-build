"""rish: Shizuku's shell on the phone, the way in when adb is down."""

from __future__ import annotations

import shutil

from ..common import capture


class Rish:
    """Shizuku's shell (uid 2000)."""

    @staticmethod
    def works() -> bool:
        """Whether rish is here and Shizuku answers."""
        return (shutil.which("rish") is not None and
                capture(["rish", "-c", "true"], timeout=20)[0] == 0)

    @staticmethod
    def run(command: str) -> str:
        """A shell command through rish; what it printed (rish exits 0 and
        drops the remote stderr whatever happened)."""
        return capture(["rish", "-c", command], timeout=120)[1]
