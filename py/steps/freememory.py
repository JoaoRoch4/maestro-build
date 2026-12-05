"""FreeMemory: the phone's background apps closed before a build (-M)."""

from __future__ import annotations

from .common import TERMUX_HOME, Failure, stream, step, termux

# The browsers -w leaves running, besides YouTube and YouTube Music: every
# Firefox and Chrome (FreeMemory.py spares what plays sound by itself). The
# boost's lists (src/boost.h: kAlwaysFreeze, kBrowsersOnAlso) are the same.
BROWSERS = ("org.mozilla.firefox", "org.mozilla.firefox_beta",
            "org.mozilla.fenix", "org.mozilla.focus", "com.android.chrome")
BROWSERS_ON_ALSO = ("com.google.android.youtube",
                    "com.google.android.apps.youtube.music")


class FreeMemory:
    """--free-memory (-M, the user's request of 2026-11-16): FreeMemory.py
    (an installed tool, Termux's ~/.local/bin) closes the background apps
    before the build, as the user runs it by hand: it force-stops the user's
    apps and kills the cached ones, sparing Termux, the security apps, the
    messengers, the keyboard and what plays sound. With -w the browsers,
    YouTube and YouTube Music are spared too."""

    SCRIPT = f"{TERMUX_HOME}/.local/bin/FreeMemory.py"

    @classmethod
    def command(cls, browsers_on: bool) -> list[str]:
        """FreeMemory.py's arguments: one --keep per app -w spares."""
        args = [cls.SCRIPT]
        if browsers_on:
            for package in (*BROWSERS, *BROWSERS_ON_ALSO):
                args += ["--keep", package]
        return args

    @classmethod
    def run(cls, browsers_on: bool) -> None:
        with step("free memory"):
            code, _ = stream(termux(*cls.command(browsers_on)))
            if code != 0:
                raise Failure(f"FreeMemory.py failed ({code})")
