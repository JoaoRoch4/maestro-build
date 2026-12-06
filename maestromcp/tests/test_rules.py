"""CLAUDE.md read at run time, and the self-build's chain."""

from __future__ import annotations

import unittest

from maestromcp import rules, selfbuild
from maestromcp.repo import BuildError


class RulesTest(unittest.TestCase):
    def test_hard_rules_come_from_claude_md(self) -> None:
        text = rules.hard_rules()
        self.assertIn("&&", text)
        self.assertNotIn("## Compilar", text)

    def test_section_stops_at_same_level(self) -> None:
        text = "# A\n## B\nb1\n### C\nc\n## D\nd\n"
        self.assertEqual(rules.section("B", text), "b1\n### C\nc")
        self.assertEqual(rules.section("Z", text), "")

    def test_diagnose(self) -> None:
        found = rules.diagnose(
            "x\nerror: no member named 'clock_cast' in namespace "
            "'std::chrono'\nerror: call to 'to_string' is ambiguous\n")
        self.assertEqual(len(found), 2)
        self.assertEqual({f["claude_md"] for f in found},
                         {"Erros que só a libc++ dá"})
        self.assertEqual(rules.diagnose("all good"), [])

    def test_known_headings_exist(self) -> None:
        for _, _, where in rules.KNOWN:
            self.assertTrue(rules.section(where), where)


class ChainTest(unittest.TestCase):
    def test_always_and(self) -> None:
        self.assertEqual(
            selfbuild.chain(True, True, True, None),
            "cmake --preset termux-tests && "
            "cmake --build build-termux-tests -j 3 && "
            "ctest --test-dir build-termux-tests -j 3 --no-tests=error && "
            "cmake --preset termux && cmake --build build-termux -j 3 && "
            "cmake --install build-termux")

    def test_each_folder_configured_without_its_cache(self) -> None:
        self.assertEqual(
            selfbuild.chain(False, True, False, "menu"),
            "{ test -f build-termux-tests/CMakeCache.txt || "
            "cmake --preset termux-tests; } && "
            "cmake --build build-termux-tests -j 3 && "
            "ctest --test-dir build-termux-tests -j 3 --no-tests=error "
            "-L menu")
        # Neither tests nor install: the program's build only.
        self.assertEqual(
            selfbuild.chain(False, False, False, None),
            "{ test -f build-termux/CMakeCache.txt || "
            "cmake --preset termux; } && cmake --build build-termux -j 3")

    def test_label_and_refusals(self) -> None:
        self.assertTrue(selfbuild.chain(False, True, False, "menu")
                        .endswith("-L menu"))
        with self.assertRaisesRegex(BuildError, "after the tests"):
            selfbuild.chain(False, False, True, None)
        with self.assertRaisesRegex(BuildError, "every test"):
            selfbuild.chain(False, True, True, "menu")
        with self.assertRaisesRegex(BuildError, "ctest label"):
            selfbuild.chain(False, True, False, "a; rm -rf /")


if __name__ == "__main__":
    unittest.main()
