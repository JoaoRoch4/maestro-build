"""--browsers-on, the boost's option (stdlib unittest).

Run in py/, with the others:
  uv run python -m unittest discover -s tests -t .
"""

from __future__ import annotations

import unittest
from pathlib import Path
from unittest import mock

from steps import runner
from steps.cli import make_parser




# The boost itself is C++ now (tests/gtest_boost.cpp); its option stays here.


class BrowsersOnOptionTest(unittest.TestCase):
    def test_its_letter_combines(self) -> None:
        args = make_parser().parse_args(["-xw"])
        self.assertTrue(args.browsers_on and args.max_optimization)

    def test_not_without_a_boost(self) -> None:
        for extra in (["-b"], ["-g"]):
            with mock.patch("sys.argv", ["buildApk.py", "-w", *extra]), \
                    mock.patch("sys.stderr"), self.assertRaises(SystemExit):
                runner.main(Path.cwd())


if __name__ == "__main__":
    unittest.main()
