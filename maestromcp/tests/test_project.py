"""The project and its runs, read from disk as maestro reads them."""

from __future__ import annotations

import os
import tempfile
import time
import unittest
from pathlib import Path

from maestromcp import project
from maestromcp.repo import BuildError


class ProjectTest(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.proj = self.root / "OwlView"
        (self.proj / "logs").mkdir(parents=True)
        (self.proj / "CMakePresets.json").write_text("{}")

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_config_order(self) -> None:
        files = project.config_files({"XDG_CONFIG_HOME": "/x",
                                      "HOME": "/h"})
        self.assertEqual(files[:2], [Path("/x/maestro/maestro.yaml"),
                                     Path("/h/.config/maestro/maestro.yaml")])
        self.assertEqual(files[2].parts[1], "data")

    def test_remembered_project(self) -> None:
        conf = self.root / "c" / "maestro"
        conf.mkdir(parents=True)
        (conf / "maestro.yaml").write_text(
            f"project: {self.proj}\nlast:\n  project: {self.proj}\n"
            "  args: [B, -x]\n")
        env = {"XDG_CONFIG_HOME": str(self.root / "c")}
        self.assertEqual(project.project(env), self.proj)
        _, config = project.load_config(env)
        self.assertEqual(config["last"]["args"], ["B", "-x"])

    def test_env_wins_and_is_checked(self) -> None:
        self.assertEqual(project.project({"MAESTRO_PROJECT": str(self.proj)}),
                         self.proj)
        with self.assertRaisesRegex(BuildError, "not a project"):
            project.project({"MAESTRO_PROJECT": str(self.root)})

    def test_no_project(self) -> None:
        with self.assertRaisesRegex(BuildError, "change proj"):
            project.project({"XDG_CONFIG_HOME": str(self.root / "none"),
                             "HOME": str(self.root / "none")})

    def test_worker_mark_is_a_whole_argument(self) -> None:
        self.assertTrue(project.is_worker(
            b"maestro\0step\0worker\0--native-rerun\0--run-log\0x\0"))
        self.assertFalse(project.is_worker(b"grep\0--native-rerunx\0"))

    def test_live_runs_check_proc(self) -> None:
        logs = self.proj / "logs"
        (logs / "buildApk-a.pid").write_text("41\n")
        (logs / "buildApk-b.pid").write_text("42\n")
        (logs / "buildApk-c.pid").write_text("junk")
        proc = self.root / "proc"
        (proc / "41").mkdir(parents=True)
        (proc / "41" / "cmdline").write_bytes(b"vim\0")
        (proc / "42").mkdir()
        (proc / "42" / "cmdline").write_bytes(b"maestro\0--native-rerun\0")
        live = project.live_runs(self.proj, proc)
        self.assertEqual([(r.pid, r.log.name) for r in live],
                         [(42, "buildApk-b.log")])

    def test_newest_log(self) -> None:
        logs = self.proj / "logs"
        old, new = logs / "buildApk-1.log", logs / "buildApk-2.log"
        old.write_text("a")
        new.write_text("b")
        os.utime(old, (time.time() - 60, time.time() - 60))
        (logs / "other.log").write_text("c")
        self.assertEqual(project.newest_log(self.proj), new)

    def test_read_log_follows(self) -> None:
        log = self.proj / "logs" / "buildApk-1.log"
        log.write_text("\x1b[32mone\x1b[0m\ntwo\n")
        first = project.read_log(log, 0, 1)
        self.assertEqual(first["lines"], ["two"])
        self.assertEqual(first["skipped_lines"], 1)
        with open(log, "a") as out:
            out.write("three\n")
        second = project.read_log(log, int(str(first["next_offset"])), 10)
        self.assertEqual(second["lines"], ["three"])
        # Past the end (a new log took its name): from the start again.
        self.assertEqual(project.read_log(log, 10**6, 10)["lines"],
                         ["one", "two", "three"])

    def test_stop_without_runs(self) -> None:
        with self.assertRaisesRegex(BuildError, "no run going on"):
            project.stop(self.proj, self.root / "proc")


if __name__ == "__main__":
    unittest.main()
