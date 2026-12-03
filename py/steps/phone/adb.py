"""adb to the phone over wireless debugging."""

from __future__ import annotations

import shutil
import sys
import time

from ..common import capture, on_pc, running_natively, termux
from .alerts import ALERTS, DEVELOPER_OPTIONS


class Adb:
    """Termux's adb, connected to the phone over wireless debugging."""

    MDNS_PORT = "5038"  # A Fedora adb server of its own, for mDNS only.

    # On the PC: the phone on the home network, then over Tailscale (from
    # anywhere); ~/CLAUDE.md, "Celular".
    PHONE_HOSTS = ("192.168.1.3", "100.91.24.11")

    @staticmethod
    def command(serial: str, *args: str) -> list[str]:
        """An adb command for the phone, run with Termux's adb."""
        return termux("adb", "-s", serial, *args)

    @staticmethod
    def connected() -> list[str]:
        """The serials the local adb server has online."""
        _, out = capture(["adb", "devices"], timeout=30)
        return [line.split("\t")[0] for line in out.splitlines()[1:]
                if line.endswith("\tdevice")]

    @classmethod
    def connect_from_pc(cls, port: str | None) -> str | None:
        """The PC's adb (no `native` there): with a port, `adb connect` to
        the phone's hosts in turn; without, a device already online."""
        if port is None:
            online = cls.connected()
            return online[0] if online else None
        for host in cls.PHONE_HOSTS:
            serial = f"{host}:{port}"
            capture(["adb", "connect", serial], timeout=20)
            if serial in cls.connected():
                return serial
        return None

    @classmethod
    def connect(cls, port: str | None = None) -> str | None:
        """`native --adb [port]`: Termux's adb connected; its serial, or
        None."""
        if on_pc():
            return cls.connect_from_pc(port)
        # `native --adb` is native-run's own (also natively), not a command.
        code, out = capture(["native", "--adb", *([port] if port else [])],
                            timeout=60)
        lines = out.strip().splitlines()
        return lines[-1].strip() if code == 0 and lines else None

    @classmethod
    def mdns_ports(cls) -> list[str]:
        """Wireless debugging ports announced over mDNS
        (_adb-tls-connect._tcp).

        Asked of a Fedora adb server of its own on MDNS_PORT, since the one
        on 5037 may be Termux's, which has no mDNS. Empty when nothing
        answers.
        """
        if shutil.which("adb") is None or running_natively():
            return []  # Natively, adb is Termux's.
        ports: list[str] = []
        try:
            for _ in range(6):  # Discovery takes a moment after it starts.
                _, out = capture(["adb", "-P", cls.MDNS_PORT, "mdns",
                                  "services"], timeout=15)
                ports = [line.split()[-1].rsplit(":", 1)[-1]
                         for line in out.splitlines()
                         if "_adb-tls-connect._tcp" in line]
                if ports:
                    break
                time.sleep(1)
        finally:
            capture(["adb", "-P", cls.MDNS_PORT, "kill-server"], timeout=15)
        return ports

    @classmethod
    def serial(cls, port: str | None, prompt: bool = True) -> str | None:
        """The phone's adb serial, connecting Termux's adb when it isn't.

        In order: the port given; an existing connection, or the port found
        through rish (Shizuku), both by `native --adb`; the ports announced
        over mDNS; and, run from a terminal (prompt), the port the user
        reads in Developer options, which this opens on the phone. Wireless
        debugging is never switched on from here: that restarts adbd and
        drops Shizuku.
        """
        if port:
            serial = cls.connect(port)
            if serial:
                return serial
            print(f"(could not connect on port {port})")
        serial = cls.connect()
        if serial:
            return serial
        for found in cls.mdns_ports():
            print(f"(wireless debugging announced over mDNS on port {found})")
            serial = cls.connect(found)
            if serial:
                return serial
        # Not in the native re-run: there stdin is the tmux pane of
        # `native`'s session, a terminal nobody types in, so the prompt hung
        # there (and opened Developer options on the phone) until the run
        # was killed.
        if prompt and sys.stdin.isatty():
            if not on_pc():  # Termux's am: the phone's own screen.
                capture(termux(*DEVELOPER_OPTIONS.split()))
            typed = input("Wireless debugging port (Developer options > "
                          "Wireless debugging on the phone; Enter to skip): ")
            if typed.strip():
                serial = cls.connect(typed.strip())
                if serial:
                    return serial
        ALERTS.no_adb("can't install or follow the app's log through it")
        return None

