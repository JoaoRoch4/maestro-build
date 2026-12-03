"""The phone, one class per file (the user's "divide o código em classes por
arquivo", 2026-10-25; buildapk/phone.py until then):

- battery.py: Battery (the temperature a build waits under);
- adb.py: Adb (Termux's adb over wireless debugging, how it connects);
- rish.py: Rish (Shizuku's shell, when adb is down);
- alerts.py: Alerts (the notifications and the voice; ALERTS is the run's);
- device.py: Phone (installing, opening and following the app).
"""

from ..variant import APP_PACKAGE, LEGACY_PACKAGE
from .adb import Adb
from .alerts import ALERTS, Alerts
from .battery import Battery
from .device import Phone
from .rish import Rish

# The app's package; the variant's is the one a run installs (the app's, or
# the debuggable APK's beside it). Never frozen by the boost (a prefix: the
# debuggable one too).
PACKAGE = APP_PACKAGE

__all__ = ["ALERTS", "LEGACY_PACKAGE", "PACKAGE", "Adb", "Alerts", "Battery",
           "Phone", "Rish"]
