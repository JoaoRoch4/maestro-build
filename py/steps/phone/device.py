"""The phone as the run reaches it: installing, opening and following the app."""

from __future__ import annotations

import shutil
import time
from collections.abc import Callable
from pathlib import Path

from ..common import Failure, capture, step, stream, termux
from ..variant import current
from .adb import Adb
from .alerts import ALERTS
from .rish import Rish


class Phone:
    """The phone through adb (serial) or, with None, through rish
    (Shizuku); the package is the run's variant's (the app's, or the
    debuggable APK's beside it)."""

    # What adb and pm print for an APK signed with another key than the
    # installed app's (the first release-signed install over a debug-signed
    # app).
    OTHER_KEY = "INSTALL_FAILED_UPDATE_INCOMPATIBLE"

    # In Download so that rish's shell can read it.
    SHARED_APK = Path("/storage/emulated/0/Download/_qtmediaplayer.apk")

    # The system's chatter left out of the app's log.
    NOISE = ("Oplus", "BufferQueue", "BufferPool", "VRI[", "ViewRootImpl",
             "HWUI", "ResourcesManager")

    def __init__(self, serial: str | None) -> None:
        self.serial = serial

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

    def check_same_key(self, lines: list[str]) -> None:
        """Stops when the installed app is signed with another key. Never
        uninstalls it: that loses the playlists, positions and settings."""
        if any(self.OTHER_KEY in line for line in lines):
            package = current().package
            raise Failure(
                f"the installed {package} is signed with another key (the "
                "debug key before 2026-10-25?); it updates only once "
                "uninstalled, which loses its data: adb uninstall "
                f"{package}, then run this again")

    def install(self, apk: Path) -> None:
        """adb install -r -g (then the package's version and update time),
        or pm install -r -g as the shell user through rish. -g grants every
        runtime permission the manifest asks for (the user's request of
        2026-11-16): no prompt on the phone after an install."""
        if self.serial is None:
            self._install_with_rish(apk)
            return
        with step(f"install (adb, {self.serial})"):
            code, lines = stream(Adb.command(self.serial, "install", "-r",
                                             "-g", str(apk)))
            self.check_same_key(lines)
            if code != 0:
                raise Failure("adb install failed")
        _, out = capture(Adb.command(self.serial, "shell", "dumpsys",
                                     "package", current().package))
        for line in out.splitlines():
            if "lastUpdateTime" in line or "versionName" in line:
                print(line.strip())

    def _install_with_rish(self, apk: Path) -> None:
        with step("install (rish, pm install)"):
            shutil.copyfile(apk, self.SHARED_APK)
            tmp = f"/data/local/tmp/{self.SHARED_APK.name}"
            code, lines = stream([
                "rish", "-c", f"cp {self.SHARED_APK} {tmp} && rm "
                f"{self.SHARED_APK} && pm install -r -g {tmp}; status=$?; "
                f"rm -f {tmp}; exit $status"])
            self.check_same_key(lines)  # rish exits 0 whatever happened.
            if code != 0:
                raise Failure("pm install failed")

    def open(self) -> bool:
        """Starts the app; True when it started."""
        if self.serial:
            args = Adb.command(self.serial, "shell", "am", "start", "-n",
                               current().activity)
        else:  # Termux's own am.
            args = termux("am", "start", "-n", current().activity)
        code, out = capture(args)
        return code == 0 and "Error" not in out and "does not exist" not in out

    def follow_log(self) -> None:
        """The app's logcat, minus the system's chatter, until Ctrl+C."""
        if self.serial is None:
            raise Failure("--log needs adb")
        pid = ""
        for _ in range(10):
            _, out = capture(Adb.command(self.serial, "shell", "pidof",
                                         current().package))
            pid = out.strip()
            if pid:
                break
            time.sleep(1)
        if not pid:
            raise Failure("the app is not running, so there is no log to "
                          "follow")
        print(f"\n==> log of {current().package} (pid {pid}); Ctrl+C to "
              "stop", flush=True)
        try:
            stream(Adb.command(self.serial, "logcat", f"--pid={pid}", "*:I"),
                   show=lambda line: not any(tag in line
                                             for tag in self.NOISE))
        except KeyboardInterrupt:
            print()
