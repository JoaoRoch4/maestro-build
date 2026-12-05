"""The phone: whether it can take a heavy build now (heat, memory), and
telling the user something through a Termux notification. A copy of
OwlView's buildmcp/phone.py: a project's scripts live in the project."""

from __future__ import annotations

import re
import shlex
from dataclasses import dataclass, field

from .repo import on_phone, run

# Android's thermal status: 0 none, 1 light, 2 moderate, 3 severe,
# 4 critical, 5 emergency, 6 shutdown. From moderate on the phone
# throttles, and a long build only gets slower and hotter.
HOT_STATUS = 2
HOT_BATTERY_C = 42.0
LOW_MEMORY_KB = 1_000_000

NOTIFY = ("P=/data/data/com.termux/files/usr; PATH=$P/bin:/system/bin; "
          "termux-notification --id claude-maestro --title "
          "'Claude: maestro' --content {text} --priority high")


@dataclass
class PhoneState:
    """What the phone says now; None where it couldn't be read."""

    adb_device: str | None = None
    thermal_status: int | None = None
    skin_c: float | None = None
    battery_c: float | None = None
    battery_level: int | None = None
    mem_available_kb: int | None = None
    problems: list[str] = field(default_factory=lambda: [])

    def heavy_ok(self) -> bool:
        """True when nothing says a heavy build would hurt now."""
        return not self.problems

    def as_dict(self) -> dict[str, object]:
        """The state as JSON for the tool's answer."""
        return {"adb_device": self.adb_device,
                "thermal_status": self.thermal_status,
                "skin_c": self.skin_c, "battery_c": self.battery_c,
                "battery_level": self.battery_level,
                "mem_available_mb": (self.mem_available_kb // 1024
                                     if self.mem_available_kb else None),
                "heavy_build_ok": self.heavy_ok(),
                "problems": self.problems}


def adb_device() -> str | None:
    """The first device adb has online (over mDNS on the phone, Tailscale
    on the PC)."""
    result = run(["adb", "devices"], timeout=20)
    for line in result.out.splitlines()[1:]:
        serial, _, state = line.partition("\t")
        if state.strip() == "device":
            return serial.strip()
    return None


def mem_available_kb() -> int | None:
    """MemAvailable from /proc/meminfo (in the proot it's the phone's)."""
    try:
        with open("/proc/meminfo", encoding="ascii") as meminfo:
            for line in meminfo:
                if line.startswith("MemAvailable:"):
                    return int(line.split()[1])
    except OSError:
        pass
    return None


def parse_thermal(text: str, state: PhoneState) -> None:
    """`dumpsys thermalservice`'s status and skin temperature."""
    status = re.search(r"Thermal Status: (\d+)", text)
    if status:
        state.thermal_status = int(status.group(1))
    skin = re.search(r"mValue=([\d.]+), mType=3,", text)
    if skin:
        state.skin_c = float(skin.group(1))


def parse_battery(text: str, state: PhoneState) -> None:
    """`dumpsys battery`'s temperature (tenths of a degree) and level."""
    temp = re.search(r"^\s*temperature: (\d+)", text, re.M)
    if temp:
        state.battery_c = int(temp.group(1)) / 10
    level = re.search(r"^\s*level: (\d+)", text, re.M)
    if level:
        state.battery_level = int(level.group(1))


def state() -> PhoneState:
    """The phone now. On the PC only adb's view of it; the memory check is
    the phone's own (lmkd kills Termux when it runs out)."""
    phone = PhoneState(adb_device=adb_device())
    if phone.adb_device:
        serial = ["adb", "-s", phone.adb_device, "shell"]
        parse_thermal(run(serial + ["dumpsys", "thermalservice"], 30).out,
                      phone)
        parse_battery(run(serial + ["dumpsys", "battery"], 30).out, phone)
    elif on_phone():
        phone.problems.append("adb has no device: heat unknown (connect "
                              "with `native --adb`)")
    if on_phone():
        phone.mem_available_kb = mem_available_kb()
        if phone.mem_available_kb is not None and \
                phone.mem_available_kb < LOW_MEMORY_KB:
            phone.problems.append(
                f"only {phone.mem_available_kb // 1024} MB available: lmkd "
                "may kill Termux mid-build (ask before freeing memory: "
                "music may be playing)")
        if phone.thermal_status is not None and \
                phone.thermal_status >= HOT_STATUS:
            phone.problems.append(f"thermal status {phone.thermal_status} "
                                  "(moderate or worse): the phone is hot")
        if phone.battery_c is not None and phone.battery_c >= HOT_BATTERY_C:
            phone.problems.append(f"battery at {phone.battery_c} °C: the "
                                  "phone is hot")
    return phone


def notify(text: str) -> str:
    """A Termux notification (one id, so each replaces the last); on the PC
    there is none to send."""
    if not on_phone():
        return "not on the phone: no notification sent"
    result = run(["native", "sh", "-c",
                  NOTIFY.format(text=shlex.quote(text))], timeout=30)
    return "sent" if result.ok else f"failed: {result.out}"
