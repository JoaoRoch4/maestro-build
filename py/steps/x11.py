"""The Termux:X11 builds, opened on Termux:X11."""

from __future__ import annotations

from pathlib import Path

from .common import Failure, native, step, stream


class TermuxX11:
    """The project's own scripts that open a Termux build: run-termux.sh
    (the app) and qml-preview.sh (the preview build, under qmlpreview)."""

    @staticmethod
    def open(build_dir: Path, preview: bool = False) -> None:
        """build_dir: the folder the build just went to (build/build-termux,
        build/build-termux-max), which run-termux.sh opens."""
        script = "qml-preview.sh" if preview else "run-termux.sh"
        with step("open on Termux:X11"):
            command = native("env", f"MEDIAPLAYER_BUILD={build_dir}", "sh", script)
            if stream(command)[0] != 0:
                raise Failure(f"{script} failed (see the output above)")
