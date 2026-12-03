"""What the phone tells the user when it can't be reached."""

from __future__ import annotations

from ..common import capture, on_pc, termux

# A tap on these notifications opens Developer options.
DEVELOPER_OPTIONS = "am start -a android.settings.APPLICATION_DEVELOPMENT_SETTINGS"


class Alerts:
    """Notifications on the phone (Termux:API) when adb or Shizuku don't
    answer. One per run: the adb warning comes once however often it's
    found down."""

    def __init__(self) -> None:
        self._adb_warned = False

    @staticmethod
    def no_access(what: str) -> None:
        """Neither adb nor Shizuku answers: the user asked to be told
        (2026-10-17). The id is adb-wifi's, so one replaces the other. Not
        from the PC: Termux:API is the phone's."""
        if on_pc():
            return
        capture(termux(
            "termux-notification", "--id", "adb-wifi", "--priority", "high",
            "--title", "maestro: sem Shizuku nem depuração sem fio",
            "--content", f"{what} Ligue o Shizuku ou a depuração sem fio. "
            "Toque para abrir as Opções do desenvolvedor.",
            "--action", DEVELOPER_OPTIONS), timeout=30)

    def no_adb(self, what: str) -> None:
        """The user is told whenever adb is down, even when rish goes on in
        its place (their request, 2026-10-25, after a build went on through
        rish unannounced): a line here, so also in the run's log, and a
        notification on the phone whose tap opens Developer options. Unlike
        the others (the user asked): an id of its own, so no other replaces
        it, three buzzes, a red light, and a voice saying it
        (termux-tts-speak, Google's Portuguese) in place of the notification
        sound, which is the system's for every notification. Once per
        run."""
        if self._adb_warned:
            return
        self._adb_warned = True
        if on_pc():
            print(f"\n(adb is down: {what}. Wireless debugging off, or its "
                  "port changed? -P PORT connects again)", flush=True)
            return
        print(f"\n(adb is down: {what}. Wireless debugging off, or its port "
              "changed? `native --adb` connects again)", flush=True)
        capture(termux(
            "termux-notification", "--id", "buildapk-adb", "--priority",
            "max", "--vibrate", "300,150,300,150,300",
            "--led-color", "ff0000",
            "--title", "⚠ maestro: o adb caiu",
            "--content", "A depuração sem fio não responde. Toque para abrir "
            "as Opções do desenvolvedor; depois `native --adb` conecta de "
            "novo.",
            "--action", DEVELOPER_OPTIONS), timeout=30)
        capture(termux("termux-tts-speak", "-l", "pt", "-n", "BR",
                       "Atenção: o adb caiu."), timeout=30)


# The run's.
ALERTS = Alerts()
