"""The boost: the other apps frozen and the phone at high performance while building."""

from __future__ import annotations

import json
import time
from collections.abc import Callable, Collection
from pathlib import Path
from types import TracebackType

from .common import Failure, available_mb, step
from .packages import packages
from .phone import ALERTS, LEGACY_PACKAGE, Phone


# The boost (see Boost): what it froze and the power settings it changed,
# kept until restored, so a run that dies is undone by the next one.
BOOST_STATE = Path(".buildApk-boost.json")


# Never frozen: Termux and what it needs, the user's security and VPN apps,
# the one before OwlView, still installed. The project's app (a prefix: its
# debuggable ones too; Boost.own()), the home screen, the keyboard and
# whatever plays sound are kept too, found at run time.
KEEP_PREFIXES = (
    "com.termux", "io.github.swiftstagrime.termuxrunner",
    "com.maazm7d.termuxhub", "moe.shizuku.", "com.anthropic.",
    "ch.protonvpn.", "proton.android.", "com.x8bit.bitwarden",
    "call.blacklist.", "com.microsoft.windowsintune.",
    LEGACY_PACKAGE,
    # Every app's WebView: suspending it breaks pages inside other apps.
    "com.google.android.webview", "com.android.webview",
    "com.google.android.trichromelibrary",
    # Messages must keep arriving during a build.
    "com.whatsapp", "org.telegram.", "org.thoughtcrime.securesms",
    # Mail: a force-stopped app gets no push until it is opened again.
    "com.microsoft.office.outlook", "com.google.android.gm", "ch.protonmail.",
    # 2FA codes may be needed meanwhile.
    "com.azure.authenticator", "com.google.android.apps.authenticator2",
)


# System apps worth freezing besides the user's own (pm list packages -3).
HEAVY_SYSTEM_APPS = (
    "com.android.chrome", "com.google.android.youtube",
    "com.google.android.apps.youtube.music",
)


# Frozen whenever installed, running or not, so they can't start mid-build
# (the user's request: every Firefox).
ALWAYS_FREEZE = (
    "org.mozilla.firefox", "org.mozilla.firefox_beta", "org.mozilla.fenix",
    "org.mozilla.focus",
)


# Kept running with --browsers-on besides the browsers (the user's request of
# 2026-11-16): YouTube and YouTube Music, which the user watches and
# listens to while building.
BROWSERS_ON_ALSO = (
    "com.google.android.youtube", "com.google.android.apps.youtube.music",
)


# A web link no app claims for itself: only a browser opens it.
ANY_SITE = "https://example.com"


Shell = Callable[[str], str]


class Boost:
    """While the build runs (with Boost(enabled):): battery saver off and
    ColorOS's high performance mode on, the other apps force-stopped and
    suspended (pm suspend: they can't start again meanwhile), cached
    processes killed. Everything goes back afterwards, even when the build
    fails. The shell user can't raise Termux's priority itself (no renice
    up across uids, no cpuset writes); Termux already runs in top-app or
    foreground with all eight cores, so the gain is power and memory.
    Neither lifts thermal throttling: at a skin temperature of 42 °C
    (thermal status 2) ColorOS capped the big cores at 1804 of 2112 MHz and
    the little ones at 1612 of 2016, whatever the power mode; doing less
    work (precompiled headers, QML as bytecode, ccache) is what helps
    there. With browsers_on (--browsers-on, the user's request of
    2026-11-15) the browsers stay out of it, running, and YouTube and
    YouTube Music too (2026-11-16)."""

    def __init__(self, enabled: bool, browsers_on: bool = False) -> None:
        self.enabled = enabled
        self.browsers_on = browsers_on
        self.shell: Shell | None = None
        self.state: dict[str, object] | None = None

    @staticmethod
    def to_freeze(running: set[str], third_party: set[str], kept: set[str],
                  own: tuple[str, ...] = ()) -> list[str]:
        """What a boost freezes: the user's apps that run, the heavy system
        ones that run, and every Firefox installed, less what is kept (own:
        prefixes kept besides KEEP_PREFIXES, the project's app)."""
        prefixes = KEEP_PREFIXES + own
        return sorted(
            package for package in
            (running & (third_party | set(HEAVY_SYSTEM_APPS))) |
            (third_party & set(ALWAYS_FREEZE))
            if package not in kept and not package.startswith(prefixes))

    @staticmethod
    def own() -> tuple[str, ...]:
        """The project's app, a prefix that keeps its debuggable ones too;
        none in a project with no app to read (packages.py), whose steps
        install nothing."""
        try:
            return (packages().app,)
        except Failure:
            return ()

    @staticmethod
    def browsers(shell: Shell, packages: Collection[str]) -> set[str]:
        """Which of packages open any web link (a BROWSABLE http VIEW of
        ANY_SITE), asked one package at a time, in one call to the phone:
        asked for every app at once, Android answers with the default
        browser alone."""
        if not packages:
            return set()
        names = " ".join(sorted(packages))
        out = shell(f"for p in {names}; do cmd package query-activities "
                    "--brief -a android.intent.action.VIEW -c "
                    f"android.intent.category.BROWSABLE -d {ANY_SITE} $p "
                    "| grep -q / && echo $p; done")
        return {line.strip() for line in out.splitlines()} & set(packages)

    @staticmethod
    def kept_packages(shell: Shell) -> set[str]:
        """What is never frozen besides KEEP_PREFIXES: the home screen, the
        keyboard, and the apps playing sound (a media session PLAYING, or
        audio focus held), so the user's music goes on."""
        kept: set[str] = set()
        home = shell("cmd package resolve-activity --brief "
                     "-a android.intent.action.MAIN "
                     "-c android.intent.category.HOME").strip().splitlines()
        if home and "/" in home[-1]:
            kept.add(home[-1].split("/")[0])
        keyboard = shell("settings get secure default_input_method").strip()
        if "/" in keyboard:
            kept.add(keyboard.split("/")[0])
        package = None
        for line in shell("dumpsys media_session").splitlines():
            if "package=" in line:
                package = line.split("package=", 1)[1].split()[0]
            elif "state=PLAYING" in line and package:
                kept.add(package)
        for line in shell("dumpsys audio").splitlines():
            if "-- pack: " in line and "loss: none" in line:
                kept.add(line.split("-- pack: ", 1)[1].split()[0])
        return kept

    @staticmethod
    def undo(shell: Shell, state: dict[str, object]) -> None:
        """Undoes a boost: unsuspends what it froze, puts the power settings
        back."""
        frozen = state.get("frozen", [])
        for package in frozen if isinstance(frozen, list) else []:
            shell(f"pm unsuspend {package}")
        if state.get("low_power") == "1":
            shell("cmd power set-mode 1")
        perf = state.get("high_performance_mode_on")
        if perf in ("0", "1"):
            shell(f"settings put system high_performance_mode_on {perf}")
        BOOST_STATE.unlink(missing_ok=True)

    @classmethod
    def restore_leftover(cls, shell: Shell | None) -> None:
        """A boost a dead run left behind, undone (--unfreeze, and every
        boost first)."""
        if not BOOST_STATE.exists() or shell is None:
            return
        state: dict[str, object] = json.loads(
            BOOST_STATE.read_text(encoding="utf-8"))
        frozen = state.get("frozen", [])
        count = len(frozen) if isinstance(frozen, list) else 0
        print(f"(undoing the boost of an earlier run: {count} apps "
              "unfrozen)")
        cls.undo(shell, state)

    @staticmethod
    def cpu_max_mhz() -> str:
        """The big cores' current frequency cap, to see the power mode
        work."""
        try:
            khz = Path("/sys/devices/system/cpu/cpu7/cpufreq/scaling_max_freq")
            return f"{int(khz.read_text()) // 1000} MHz"
        except (OSError, ValueError):
            return "?"

    def __enter__(self) -> Boost:
        shell = Phone.shell() if self.enabled else None
        self.restore_leftover(shell)
        if shell is None:
            if self.enabled:
                print("\n(no adb or Shizuku: building without the boost)")
                ALERTS.no_access("Compilando sem congelar os outros apps.")
            return self
        with step("boost"):
            before_mb, before_cap = available_mb(), self.cpu_max_mhz()
            low_power = shell("settings get global low_power").strip()
            # ColorOS keeps it in the system table, not global.
            perf = shell("settings get system high_performance_mode_on").strip()
            third_party = {line.split(":", 1)[1].strip() for line in
                           shell("pm list packages -3").splitlines()
                           if line.startswith("package:")}
            running = {line.strip().split(":")[0] for line in
                       shell("ps -A -o NAME").splitlines()[1:]}
            kept = self.kept_packages(shell)
            frozen = self.to_freeze(running, third_party, kept, self.own())
            if self.browsers_on:
                browsers = (self.browsers(shell, frozen) |
                            set(BROWSERS_ON_ALSO))
                kept |= browsers
                frozen = [package for package in frozen
                          if package not in browsers]
            state: dict[str, object] = {"low_power": low_power,
                                        "high_performance_mode_on": perf,
                                        "frozen": frozen}
            # Written first: if this run dies, the next one undoes it.
            BOOST_STATE.write_text(json.dumps(state), encoding="utf-8")
            self.shell, self.state = shell, state
            shell("cmd power set-mode 0; "
                  "settings put system high_performance_mode_on 1")
            if frozen:
                shell("; ".join(f"am force-stop {package}; "
                                f"pm suspend {package} >/dev/null"
                                for package in frozen))
            shell("am kill-all")
            time.sleep(2)
            print(f"froze {len(frozen)} apps ({', '.join(frozen) or 'none'}); "
                  f"kept {', '.join(sorted(kept)) or 'nothing extra'}")
            print(f"free memory {before_mb} -> {available_mb()} MB; big "
                  f"cores' cap {before_cap} -> {self.cpu_max_mhz()}")
        return self

    def __exit__(self, kind: type[BaseException] | None,
                 error: BaseException | None,
                 trace: TracebackType | None) -> None:
        if self.shell is not None and self.state is not None:
            with step("unboost"):
                self.undo(self.shell, self.state)
