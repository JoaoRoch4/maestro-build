"""The screen's colors for a run log's lines (stdlib unittest).

Run from the project's root, on either side:
  uv run --project maestro/py python -m unittest discover -s tests -t .
  (in maestro/py)
"""

from __future__ import annotations

import re
import unittest

from steps.linecolor import (
    BLUE, BOLD_RED, CYAN, DIM, GREEN, MAGENTA, RED, RESET, YELLOW,
    LineColor,
)

ANSI = re.compile(r"\033\[[0-9;]*m")


def plain(text: str) -> str:
    return ANSI.sub("", text)


class LineColorTest(unittest.TestCase):

    def test_each_line_gets_the_time_since_the_one_before(self) -> None:
        colors = LineColor()
        first = colors.paint("12:00:00   0:00  ==> build\n")
        second = colors.paint("12:00:08   0:08  [1/2] x.cpp\n")
        third = colors.paint("12:00:40   0:40  [2/2] y.cpp\n")
        self.assertEqual(plain(first), "12:00:00   0:00    +0s  ==> build\n")
        self.assertEqual(plain(second),
                         "12:00:08   0:08    +8s  [1/2] x.cpp\n")
        self.assertEqual(plain(third),
                         "12:00:40   0:40   +32s  [2/2] y.cpp\n")
        self.assertIn(f"{DIM}   +0s{RESET}", first)
        self.assertIn(f"{YELLOW}   +8s{RESET}", second)
        self.assertIn(f"{RED}  +32s{RESET}", third)
        # Every column a color of its own.
        self.assertTrue(first.startswith(
            f"{BLUE}12:00:00{RESET} {MAGENTA}  0:00{RESET} "))

    def test_a_minute_or_more_and_midnight(self) -> None:
        colors = LineColor()
        colors.paint("23:59:00   1:00  a\n")
        self.assertIn("+1:30", plain(colors.paint("00:00:30   2:30  b\n")))

    def test_the_text_takes_the_color_of_its_kind(self) -> None:
        colors = LineColor()
        self.assertIn(f"{CYAN}==> sign{RESET}",
                      colors.paint("10:00:00   0:01  ==> sign\n"))
        self.assertIn(f"{BOLD_RED}FAILED: x.o{RESET}",
                      colors.paint("10:00:00   0:01  FAILED: x.o\n"))
        self.assertIn(f"{BOLD_RED}a.cpp:3: error: no{RESET}",
                      colors.paint("10:00:00   0:01  a.cpp:3: error: no\n"))
        self.assertIn(f"{YELLOW}a.cpp:3: warning: x{RESET}",
                      colors.paint("10:00:00   0:01  a.cpp:3: warning: x\n"))
        self.assertIn(f"{GREEN}Done in 3:00{RESET}",
                      colors.paint("10:00:00   3:00  Done in 3:00\n"))
        # -Werror in a command line is no error.
        line = "10:00:00   0:01  clang -Werror x.cpp\n"
        self.assertNotIn(BOLD_RED, colors.paint(line))

    def test_lines_without_a_stamp(self) -> None:
        colors = LineColor()
        self.assertEqual(colors.paint("\n"), "\n")
        self.assertEqual(colors.paint("plain\n"), "plain\n")
        self.assertEqual(colors.paint("buildApk: no adb\n"),
                         f"{BOLD_RED}buildApk: no adb{RESET}\n")


if __name__ == "__main__":
    unittest.main()
