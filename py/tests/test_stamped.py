"""The run log's stamps (the hour and the run's time on every line)
(stdlib unittest). The step `gradle and java` went to maestro's C++.

Run in py/, on either side:
  uv run python -m unittest discover -s tests -t .
"""

from __future__ import annotations

import io
import os
import re
import time
import unittest
from datetime import datetime
from pathlib import Path

from steps.stamped import Stamped, length


STAMP = re.compile(r"^\d\d:\d\d:\d\d +\d+:\d\d  ")


class StampedTest(unittest.TestCase):

    def test_every_line_starts_with_the_hour_and_the_runs_time(self) -> None:
        out = io.StringIO()
        stamped = Stamped(out, time.time() - 75)
        stamped.write("==> boost\nfroze 3 apps")
        stamped.write(" (a, b, c)\n\n==> boost: 5.6 s\n")
        lines = out.getvalue().splitlines()
        self.assertEqual(len(lines), 4)
        for line in (lines[0], lines[1], lines[3]):
            self.assertRegex(line, STAMP)
            self.assertIn(" 1:15  ", line)
        # A line written in pieces is stamped once; blank lines stay blank.
        self.assertTrue(lines[1].endswith("froze 3 apps (a, b, c)"))
        self.assertEqual(lines[2], "")

    def test_the_start_comes_from_the_logs_name(self) -> None:
        start = Stamped.start_of(
            Path("logs/buildApk-android-20261120-061119.log"))
        self.assertEqual(datetime.fromtimestamp(start),
                         datetime(2026, 11, 20, 6, 11, 19))

    def test_lengths(self) -> None:
        self.assertEqual(length(7), "0:07")
        self.assertEqual(length(666), "11:06")
        self.assertEqual(length(3725), "1:02:05")


if __name__ == "__main__":
    os.chdir(Path(__file__).resolve().parents[2])
    unittest.main()
