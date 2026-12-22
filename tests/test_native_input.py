"""Real title bar input runs on hosted Windows runners (.github/workflows/native-input.yml) and is refused elsewhere."""
import os
from pathlib import Path
import subprocess
import sys
import unittest
from unittest import mock

import native_input as native

SCRIPT = Path(native.__file__).resolve()


class NativeInput(unittest.TestCase):
    def test_only_a_hosted_windows_runner_counts(self):
        self.assertTrue(native.hosted(native.HOSTED, 'nt'))
        self.assertFalse(native.hosted(native.HOSTED, 'posix'))
        for key in native.HOSTED:
            for value in ('', 'self-hosted', None):
                env = {k: v for k, v in {**native.HOSTED, key: value}.items() if v is not None}
                self.assertFalse(native.hosted(env, 'nt'), (key, value))

    def test_it_refuses_here(self):
        if native.hosted(os.environ, os.name):
            self.skipTest('a hosted Windows runner')
        # The program does not exist, so only the refusal can give this exit code.
        run = subprocess.run([sys.executable, '-B', SCRIPT, 'no-such-program.exe'], capture_output=True, timeout=30)
        self.assertEqual(run.returncode, native.REFUSED, run.stderr)

    def test_a_program_that_never_shows_is_stopped(self):
        start, started = subprocess.Popen, []

        def sleeper(_):
            started.append(start([sys.executable, '-c', 'import time; time.sleep(60)']))
            self.addCleanup(started[0].wait)
            self.addCleanup(started[0].kill)
            return started[0]

        with mock.patch.object(native.ct, 'WinDLL', create=True), mock.patch.object(native.subprocess, 'Popen', sleeper), \
                mock.patch.object(native, 'wait_for', side_effect=AssertionError('not shown')):
            with self.assertRaisesRegex(AssertionError, 'not shown'):
                native.Desk('Calculator.exe')
        self.assertIsNotNone(started[0].poll())


if __name__ == '__main__':
    unittest.main()
