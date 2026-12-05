"""-M (--free-memory): FreeMemory.py's arguments and the option's rules
(stdlib unittest).

Run in py/, with the others:
  uv run python -m unittest discover -s tests -t .
"""

from __future__ import annotations

import unittest
from pathlib import Path
from unittest import mock

from steps import runner
from steps.cli import make_parser


class FreeMemoryTest(unittest.TestCase):
    # FreeMemory.py's arguments are C++ now (tests/gtest_devicesteps.cpp).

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
