"""The engine's own tests run as a Windows console program."""
import os
import platform
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_native import launch, windows_path

BUILD = Path(os.environ["IMPOSSIBLE_BUILD"])
SECONDS = 90   # a normal run takes a few seconds; the program also caps its own memory (256 MB)


@unittest.skipUnless(os.name == "nt" or "microsoft" in platform.release().lower(), "needs Windows, directly or through WSL")
class Engine(unittest.TestCase):
    def test_engine(self):
        self.run_program("engine-tests.exe")

    def test_store(self):
        self.run_program("store-tests.exe")

    def test_standard(self):
        self.run_program("standard-tests.exe", "--controls")
        self.run_program("Calculator.exe", "--one-frame")

    def test_redraw_light(self):
        self.run_program("standard-tests.exe", "--redraw-light")

    def test_redraw_dark(self):
        self.run_program("standard-tests.exe", "--redraw-dark")

    def test_redraw_contrast(self):
        self.run_program("standard-tests.exe", "--redraw-contrast")

    def test_standard_fit_dark(self):
        self.run_program("standard-tests.exe", "--fit-dark")

    def test_standard_fit_light(self):
        self.run_program("standard-tests.exe", "--fit-light")

    def run_program(self, name, *args):
        launch([windows_path(BUILD / name), *args], True, SECONDS)


if __name__ == "__main__":
    unittest.main()
