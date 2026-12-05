"""The phone, one class per file (the user's "divide o código em classes por
arquivo", 2026-10-25; buildapk/phone.py until then):

- battery.py: Battery (the temperature a build waits under).

adb, rish, the alerts and installing, opening and following the app are
maestro's C++ since 2026-12-05 (src/phone.cpp, `maestro step install`), and
so is the boost (src/boost.cpp).
"""

from .battery import Battery

__all__ = ["Battery"]
