"""The phone as the boost reaches it: a shell as the shell user. Installing,
opening and following the app are maestro's C++ since 2026-12-05
(src/phone.cpp, `maestro step install`)."""

from __future__ import annotations

from collections.abc import Callable

from ..common import capture
from .adb import Adb
from .alerts import ALERTS
from .rish import Rish


class Phone:
    """The phone through adb or, when adb is down, rish (Shizuku)."""

    @staticmethod
    def shell() -> Callable[[str], str] | None:
        """A way to run shell commands on the phone as the shell user: adb
        when connected, else rish; None with neither."""
        serial = Adb.connect()
        if serial:
            return lambda command: capture(
                Adb.command(serial, "shell", command), timeout=120)[1]
        ALERTS.no_adb("the boost goes on through rish (Shizuku), if it "
                      "answers")
        return Rish.run if Rish.works() else None
