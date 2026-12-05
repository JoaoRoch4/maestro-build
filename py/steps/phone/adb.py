"""adb to the phone over wireless debugging: what the boost still needs
(Phone.shell()). Finding the serial (mDNS, the prompt), installing, opening
and the log are maestro's C++ since 2026-12-05 (src/phone.cpp, `maestro
step install`)."""

from __future__ import annotations

from ..common import capture, on_pc, termux


class Adb:
    """Termux's adb, connected to the phone over wireless debugging."""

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
