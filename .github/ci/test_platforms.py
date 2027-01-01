import unittest

from platforms import ALL, platforms


class Selection(unittest.TestCase):
    def test_metadata(self):
        self.assertEqual(platforms(["README.md", "docs/readme/README.es.md", ".github/cla/check.py",
                                    ".github/workflows/cla.yml", ".github/workflows/web.yml"]), set())

    def test_platforms(self):
        self.assertEqual(platforms(["app/src/capture_linux.cpp", "app/src/target_kwin.cpp",
                                    "app/src/hypr/session.cpp", "README.md"]), {"linux"})
        self.assertEqual(platforms(["app/src/video_win.cpp", "app/src/camera_win.h"]), {"windows"})
        self.assertEqual(platforms(["app/src/macos/input.h", "app/macos/build.sh"]), {"mac", "intel"})
        self.assertEqual(platforms(["app/src/capture_linux.cpp", "app/src/video_win.cpp"]),
                         {"linux", "windows"})

    def test_cross_platform(self):
        self.assertEqual(platforms(["app/src/session.cpp"]), {"linux", "windows", "mac"})
        self.assertEqual(platforms(["app/src/session.cpp", "app/tests/mac.mm"]), ALL)

    def test_full(self):
        for path in ("app/CMakeLists.txt", ".github/workflows/tests.yml", "unknown", "app/src/macos/keys.h", "app/tests/run_all.sh"):
            self.assertEqual(platforms([path, "README.md"]), ALL)
        self.assertEqual(platforms([]), ALL)
        self.assertEqual(platforms(["README.md"], full=True), ALL)


if __name__ == "__main__":
    unittest.main()
