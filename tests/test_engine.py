"""The engine's own tests run as a Windows console program."""
import os
import platform
import sys
import unittest
from concurrent.futures import ThreadPoolExecutor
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

    def test_redraw(self):
        """Every partial picture against a whole one: about 6,500 for each theme and window, two runs at a time."""
        with ThreadPoolExecutor(2) as pool:
            runs = {theme: pool.submit(self.run_program, "standard-tests.exe", f"--redraw-{theme}", seconds=900)
                    for theme in ("light", "dark", "contrast", "small-light", "small-dark", "small-contrast")}
            for theme, run in runs.items():
                with self.subTest(theme=theme):
                    run.result()

    def test_standard_fit_dark(self):
        self.run_program("standard-tests.exe", "--fit-dark")

    def test_standard_fit_light(self):
        self.run_program("standard-tests.exe", "--fit-light")

    def run_program(self, name, *args, seconds=SECONDS):
        launch([windows_path(BUILD / name), *args], True, seconds)


if __name__ == "__main__":
    unittest.main()
