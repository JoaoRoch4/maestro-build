"""The phone's battery temperature, before a build starts."""

from __future__ import annotations

import json

from ..common import Failure, capture, termux


class Battery:
    """The battery's temperature (termux-battery-status)."""

    # Above this no build starts: the user's choice on 2026-10-16 (it was
    # 42), so in practice ColorOS's own thermal limits rule. A lithium
    # battery ages fast above about 60 °C, and the phone shuts down first.
    HOT_CELSIUS = 90.0

    @staticmethod
    def celsius() -> float | None:
        """Its temperature, or None when Termux:API doesn't say."""
        code, out = capture(termux("termux-battery-status"), timeout=30)
        try:
            return float(json.loads(out)["temperature"])
        except (ValueError, KeyError, TypeError):
            print(f"(no battery temperature: termux-battery-status gave "
                  f"{code})")
            return None

    @classmethod
    def check(cls, force: bool) -> None:
        """Refuses to start when the phone is hot, unless forced."""
        celsius = cls.celsius()
        if celsius is None:
            return
        print(f"Battery at {celsius:.1f} °C")
        if celsius >= cls.HOT_CELSIUS and not force:
            raise Failure(f"the phone is at {celsius:.1f} °C: let it cool "
                          "down, or pass --force")
