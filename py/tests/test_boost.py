"""The boost's choice of apps to freeze, and --browsers-on (stdlib unittest).

Run in py/, with the others:
  uv run python -m unittest discover -s tests -t .
"""

from __future__ import annotations

import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from steps import runner
from steps.boost import Boost
from steps.cli import make_parser

# The root of the project maestro builds: $MAESTRO_PROJECT, the variable
# maestro itself takes, or else OwlView beside this repository.
ROOT = Path(os.environ.get("MAESTRO_PROJECT")
            or Path(__file__).resolve().parents[3] / "OwlView").expanduser()



class FakePhone:
    """The shell of a phone with Firefox, Chrome, YouTube, YouTube Music and
    a game running, Firefox the default browser; it keeps every command it
    was given."""

    BROWSERS = ("org.mozilla.firefox", "com.android.chrome")

    def __init__(self) -> None:
        self.commands: list[str] = []

    def __call__(self, command: str) -> str:
        self.commands.append(command)
        if command.startswith("pm list packages -3"):
            return "package:org.mozilla.firefox\npackage:com.game\n"
        if command.startswith("ps -A"):
            return ("NAME\norg.mozilla.firefox\ncom.android.chrome\n"
                    "com.google.android.youtube\n"
                    "com.google.android.apps.youtube.music\n"
                    "com.game\ncom.termux\n")
        if command.startswith("for p in"):  # Boost.browsers
            asked = command.split("for p in ", 1)[1].split(";", 1)[0].split()
            return "".join(f"{p}\n" for p in asked if p in self.BROWSERS)
        return ""

    def suspended(self) -> set[str]:
        return {part.split()[2] for command in self.commands
                for part in command.split("; ") if part.startswith("pm suspend")}


class BoostTest(unittest.TestCase):
    def test_what_it_freezes(self) -> None:
        running = {"com.game", "com.android.chrome", "com.termux", "com.other"}
        third_party = {"com.game", "org.mozilla.fenix", "com.termux",
                       "com.idle"}
        # The game and Chrome run; Fenix is a Firefox, frozen running or not;
        # Termux is never frozen, an idle app is left alone, and a kept one
        # (the keyboard, music) stays.
        self.assertEqual(
            Boost.to_freeze(running, third_party, kept=set()),
            ["com.android.chrome", "com.game", "org.mozilla.fenix"])
        self.assertEqual(
            Boost.to_freeze(running, third_party, kept={"com.game"}),
            ["com.android.chrome", "org.mozilla.fenix"])

    def test_browsers_asked_one_package_at_a_time_in_one_call(self) -> None:
        phone = FakePhone()
        found = Boost.browsers(phone, ["com.game", "org.mozilla.firefox",
                                       "com.android.chrome"])
        self.assertEqual(found, {"org.mozilla.firefox", "com.android.chrome"})
        self.assertEqual(len(phone.commands), 1)
        self.assertIn("android.intent.category.BROWSABLE", phone.commands[0])
        self.assertEqual(Boost.browsers(phone, []), set())
        self.assertEqual(len(phone.commands), 1)  # Nothing to ask.

    def boosted(self, browsers_on: bool) -> set[str]:
        """What a boost suspends on FakePhone's phone."""
        phone = FakePhone()
        cwd = os.getcwd()
        with tempfile.TemporaryDirectory() as folder:
            os.chdir(folder)  # .buildApk-boost.json goes here.
            try:
                with mock.patch("steps.boost.Phone.shell", lambda: phone), \
                        mock.patch("steps.boost.available_mb", lambda: 0), \
                        mock.patch("steps.boost.time.sleep"), \
                        mock.patch("sys.stdout"):
                    with Boost(True, browsers_on):
                        suspended = phone.suspended()
                    self.assertFalse(Path(".buildApk-boost.json").exists())
            finally:
                os.chdir(cwd)
        return suspended

    def test_browsers_on_leaves_the_browsers_and_youtube_running(self) -> None:
        self.assertEqual(self.boosted(browsers_on=False),
                         {"com.android.chrome", "com.game",
                          "org.mozilla.firefox", "com.google.android.youtube",
                          "com.google.android.apps.youtube.music"})
        # The user's request of 2026-11-16: YouTube and YouTube Music too.
        self.assertEqual(self.boosted(browsers_on=True), {"com.game"})


class BrowsersOnOptionTest(unittest.TestCase):
    def test_its_letter_combines(self) -> None:
        args = make_parser().parse_args(["-xw"])
        self.assertTrue(args.browsers_on and args.max_optimization)

    def test_not_without_a_boost(self) -> None:
        for extra in (["-b"], ["-g"]):
            with mock.patch("sys.argv", ["buildApk.py", "-w", *extra]), \
                    mock.patch("sys.stderr"), self.assertRaises(SystemExit):
                runner.main(ROOT)


if __name__ == "__main__":
    unittest.main()
