"""The engine's own tests run as a Windows console program."""
import os
import platform
import subprocess
import unittest
from pathlib import Path

BUILD = Path(os.environ["IMPOSSIBLE_BUILD"])
SECONDS = 90   # a normal run takes a few seconds; the program also caps its own memory (256 MB)


@unittest.skipUnless(os.name == "nt" or "microsoft" in platform.release().lower(), "needs Windows, directly or through WSL")
class Engine(unittest.TestCase):
    def test_engine(self):
        self.run_program("engine-tests.exe")

    def test_store(self):
        self.run_program("store-tests.exe")

    def test_standard(self):
        self.run_program("standard-tests.exe")
        self.run_program("Calculator.exe", "--one-frame")

    def run_program(self, name, *args):
        # Our own process group, so a timeout stops this run's tree and no other.
        process = subprocess.Popen([str(BUILD / name), *args], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                   start_new_session=os.name != "nt")
        try:
            output, _ = process.communicate(timeout=SECONDS)
        except subprocess.TimeoutExpired:
            if os.name == "nt":
                # By the id of the process this test started, with its children.
                subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True)
            else:
                # From WSL the id is the launcher's; stopping its group stops the Windows program it runs.
                os.killpg(process.pid, 9)
            process.communicate()
            self.fail(f"{name} did not finish in {SECONDS} seconds")
        self.assertEqual(process.returncode, 0, output.decode("utf-8", "replace"))


if __name__ == "__main__":
    unittest.main()
