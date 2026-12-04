"""The app's packages, read from the project (steps/packages.py; stdlib
unittest).

Run in py/, with the others:
  uv run python -m unittest discover -s tests -t .
"""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from steps.common import Failure
from steps.packages import Packages, macro
from steps.variant import Variant
from tests.fakeproject import APP, CLASSES, HEADER, fake_project, write
from tests.project import project_root

# OwlView's CMakeLists.txt before 2026-12-03 and on the legacy branch: the
# classes' package written there.
OLD_CMAKE = ('set_target_properties(MediaPlayerApp PROPERTIES\n'
             f'    QT_ANDROID_PACKAGE_NAME "{CLASSES}"\n)\n')
# Its android/build.gradle.kts from 0.0.1 until 2026-12-03.
OLD_GRADLE = ('    defaultConfig {\n'
              f'        applicationId = flavour.getProperty("appId", "{APP}")\n')
# The legacy branch's android/build.gradle (Groovy): no applicationId, so
# Gradle's is the namespace; only the debuggable one's suffix.
LEGACY_GRADLE = ("    namespace = androidPackageName\n"
                 "            applicationIdSuffix = "
                 "flavour.getProperty('debugSuffix', '.debug')\n")


def read(files: dict[str, str]) -> Packages:
    """The packages of a project of files."""
    with tempfile.TemporaryDirectory() as folder:
        write(Path(folder), files)
        return Packages.of(Path(folder))


class MacroTest(unittest.TestCase):
    def test_a_one_line_definition(self) -> None:
        header = ('#define OWL_APP_ID "a.b"\n#define OWL_PORT 8745\n'
                  '#define OWL_JAVA_CLASS(name) OWL_JAVA_PACKAGE "." name\n')
        self.assertEqual(macro(header, "OWL_APP_ID"), "a.b")
        # A number, a macro of macros or another name is no package.
        self.assertIsNone(macro(header, "OWL_PORT"))
        self.assertIsNone(macro(header, "OWL_JAVA_CLASS"))
        self.assertIsNone(macro(header, "OWL_APP"))

    def test_as_cmake_reads_it(self) -> None:
        # Broken after its name by clang-format: one line again.
        self.assertEqual(macro('#define OWL_APP_ID \\\n    "a.b"\n',
                               "OWL_APP_ID"), "a.b")
        # Anything after the text, a comment, is a line CMake skips.
        self.assertIsNone(macro('#define OWL_APP_ID "a.b" // x\n',
                                "OWL_APP_ID"))


class PackagesTest(unittest.TestCase):
    def test_both_from_the_header(self) -> None:
        header = HEADER + '#define OWL_OTHER "x"\n'
        self.assertEqual(read({"src/core/addresses.h": header}),
                         Packages(APP, CLASSES))

    def test_the_header_before_it_had_the_id(self) -> None:
        """OwlView on 2026-12-03, before OWL_APP_ID: the id from Gradle."""
        header = f'#define OWL_JAVA_PACKAGE "{CLASSES}"\n'
        self.assertEqual(read({"src/core/addresses.h": header,
                               "android/build.gradle.kts": OLD_GRADLE}),
                         Packages(APP, CLASSES))

    def test_no_header(self) -> None:
        """OwlView 0.0.1: both from the build files."""
        self.assertEqual(read({"CMakeLists.txt": OLD_CMAKE,
                               "android/build.gradle.kts": OLD_GRADLE}),
                         Packages(APP, CLASSES))
        self.assertEqual(read({"CMakeLists.txt": OLD_CMAKE,
                               "android/build.gradle":
                                   'applicationId "a.b"\n'}),
                         Packages("a.b", CLASSES))

    def test_the_legacy_branch(self) -> None:
        """No applicationId: Gradle's id is the classes' package."""
        self.assertEqual(read({"CMakeLists.txt": OLD_CMAKE,
                               "android/build.gradle": LEGACY_GRADLE}),
                         Packages(CLASSES, CLASSES))

    def test_what_cant_be_read_fails(self) -> None:
        with self.assertRaisesRegex(Failure, "OWL_JAVA_PACKAGE"):
            read({"README.md": "no app\n"})
        # An applicationId that is no string: no guess at it.
        with self.assertRaisesRegex(Failure, "applicationId"):
            read({"CMakeLists.txt": OLD_CMAKE,
                  "android/build.gradle.kts":
                      'applicationId = addresses["OWL_APP_ID"]\n'})

    def test_the_variant_asks_the_cwds_project(self) -> None:
        with fake_project({"src/core/addresses.h":
                           '#define OWL_APP_ID "a.b"\n'
                           '#define OWL_JAVA_PACKAGE "c.d"\n'}):
            self.assertEqual(Variant(debuggable=True).package, "a.b.debug")
            self.assertEqual(Variant(debuggable=False).activity,
                             "a.b/c.d.PlayerActivity")
        with fake_project({"README.md": ""}), \
                self.assertRaises(Failure):
            _ = Variant(debuggable=False).package

    def test_the_project_names_both_in_its_header(self) -> None:
        """The project maestro builds (tests/project.py) has both macros,
        so its Gradle and its configure take the same ones."""
        root = project_root()
        header = (root / "src/core/addresses.h").read_text()
        self.assertIsNotNone(macro(header, "OWL_APP_ID"))
        self.assertIsNotNone(macro(header, "OWL_JAVA_PACKAGE"))
        self.assertEqual(Packages.of(root),
                         Packages(str(macro(header, "OWL_APP_ID")),
                                  str(macro(header, "OWL_JAVA_PACKAGE"))))


if __name__ == "__main__":
    unittest.main()
