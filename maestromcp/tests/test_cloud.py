"""The lines of a failed maestro.yml log that say why."""

from __future__ import annotations

import unittest

from maestromcp import cloud


class SignsTest(unittest.TestCase):
    def test_prefix_and_noise_go(self) -> None:
        log = ("maestro\tBuild\t2026-12-05T20:16:48.48Z -- Performing Test "
               "X - Failed\n"
               "maestro\tBuild\t2026-12-05T20:19:36.29Z ld.lld: error: "
               "undefined symbol: qsort_r\n"
               "maestro\tBuild\t2026-12-05T20:19:36.30Z all fine\n")
        self.assertEqual(cloud.signs(log),
                         ["ld.lld: error: undefined symbol: qsort_r"])


if __name__ == "__main__":
    unittest.main()
