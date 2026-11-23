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
        process = subprocess.Popen([str(BUILD / "engine-tests.exe")], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        try:
            output, _ = process.communicate(timeout=SECONDS)
        except subprocess.TimeoutExpired:
            # Stop the whole tree: killing the launcher alone can leave the Windows process running.
            subprocess.run(["taskkill.exe", "/F", "/T", "/IM", "engine-tests.exe"], capture_output=True)
            process.kill()
            process.communicate()
            self.fail(f"engine-tests.exe did not finish in {SECONDS} seconds")
        self.assertEqual(process.returncode, 0, output.decode("utf-8", "replace"))


if __name__ == "__main__":
    unittest.main()
