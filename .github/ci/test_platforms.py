import unittest
from unittest.mock import patch

from reuse import already_tested

from platforms import ALL, NORMAL, platforms


class Selection(unittest.TestCase):
    def test_metadata(self):
        self.assertEqual(platforms(["README.md", "docs/readme/README.es.md", ".github/cla/check.py",
                                    ".github/workflows/cla.yml", ".github/workflows/web.yml"]), set())

    def test_platforms(self):
        self.assertEqual(platforms(["app/src/capture_linux.cpp", "app/src/target_kwin.cpp",
                                    "README.md"]), {"linux"})
        self.assertEqual(platforms(["app/src/hypr/session.cpp"]), {"linux", "hypr"})
        self.assertEqual(platforms(["app/src/clipboard.cpp"]), NORMAL | {"hypr"})
        self.assertEqual(platforms(["app/src/target_linux.cpp"]), {"linux", "hypr"})
        self.assertEqual(platforms(["app/src/video_win.cpp", "app/src/camera_win.h"]), {"windows"})
        self.assertEqual(platforms(["app/src/macos/input.h", "app/macos/build.sh"]), {"mac"})
        self.assertEqual(platforms(["app/src/capture_linux.cpp", "app/src/video_win.cpp"]),
                         {"linux", "windows"})

    def test_cross_platform(self):
        self.assertEqual(platforms(["app/src/session.cpp"]), {"linux", "windows", "mac"})
        self.assertEqual(platforms(["app/src/session.cpp", "app/tests/mac.mm"]), NORMAL)

    def test_full(self):
        for path in ("app/CMakeLists.txt", ".github/workflows/tests.yml"):
            self.assertEqual(platforms([path, "README.md"]), ALL - {"intel"})
        for path in ("unknown", "app/src/macos/keys.h", "app/tests/run_all.sh"):
            self.assertEqual(platforms([path]), NORMAL)
        self.assertEqual(platforms([]), ALL - {"intel"})
        self.assertEqual(platforms(["README.md"], full=True), ALL)


class Reuse(unittest.TestCase):
    def setUp(self):
        self.sha, self.base, self.tree = "a" * 40, "b" * 40, "c" * 40
        self.pr = {"merge_commit_sha": self.sha, "number": 45, "merged_at": "today",
                   "base": {"ref": "main"}, "head": {"sha": "d" * 40}}
        self.run = {"id": 7, "head_sha": "d" * 40, "event": "pull_request", "conclusion": "success"}
        self.step = {"name": f"PR 45 base {self.base} tree {self.tree}", "conclusion": "success"}
        self.job = {"name": "Ubuntu 24.04", "conclusion": "success", "steps": [self.step]}

    def check(self, base=None, tree=None):
        data = [[self.pr], {"workflow_runs": [self.run]}, {"jobs": [self.job]}]
        with patch("reuse.api", side_effect=data):
            return already_tested(self.sha, base or self.base, tree or self.tree)

    def test_exact_merge_only(self):
        self.assertTrue(self.check())
        self.assertFalse(self.check(base="e" * 40))
        self.assertFalse(self.check(tree="e" * 40))
        self.pr["merge_commit_sha"] = "e" * 40
        self.assertFalse(self.check())

    def test_fail_closed(self):
        for item, field, value in [(self.run, "conclusion", "failure"), (self.run, "event", "push"),
                                   (self.job, "conclusion", "cancelled"), (self.step, "conclusion", "skipped"),
                                   (self.run, "head_sha", "f" * 40), (self.pr, "number", 46)]:
            with patch.dict(item, {field: value}):
                self.assertFalse(self.check())
        with patch("reuse.api", side_effect=TimeoutError()):
            self.assertFalse(already_tested(self.sha, self.base, self.tree))


if __name__ == "__main__":
    unittest.main()
