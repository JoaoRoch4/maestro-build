"""-M (--free-memory): FreeMemory.py's arguments and the option's rules
(stdlib unittest).

Run from the project's root, with the others:
  uv run --project maestro/py python -m unittest discover -s tests -t .
  (in maestro/py)
"""

from __future__ import annotations

import unittest
from pathlib import Path
from unittest import mock

from steps import runner
from steps.cli import make_parser
from steps.freememory import FreeMemory


class FreeMemoryTest(unittest.TestCase):
    def test_alone_it_spares_what_freememory_spares(self) -> None:
        self.assertEqual(FreeMemory.command(browsers_on=False),
                         [FreeMemory.SCRIPT])

    def test_with_w_the_browsers_and_youtube_stay(self) -> None:
        args = FreeMemory.command(browsers_on=True)
        kept = {args[i + 1] for i, arg in enumerate(args) if arg == "--keep"}
        for package in ("org.mozilla.firefox", "com.android.chrome",
                        "com.google.android.youtube",
                        "com.google.android.apps.youtube.music"):
            self.assertIn(package, kept)

    def test_its_letter_combines(self) -> None:
        args = make_parser().parse_args(["-xMw"])
        self.assertTrue(args.free_memory and args.browsers_on and
                        args.max_optimization)

    def test_not_with_the_cloud(self) -> None:
        with mock.patch("sys.argv", ["buildApk.py", "-M", "-g"]), \
                mock.patch("sys.stderr"), self.assertRaises(SystemExit):
            runner.main(Path(__file__).resolve().parents[2])


if __name__ == "__main__":
    unittest.main()
