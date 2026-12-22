"""Real title bar input runs on hosted Windows runners (.github/workflows/native-input.yml) and is refused elsewhere."""
import os
from pathlib import Path
import signal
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

    def test_every_device_has_every_operation(self):
        table = native.table()
        self.assertEqual(set(table), {'touch', 'pen', 'mouse', 'keyboard'})
        for name, acts in table.items():
            self.assertEqual(set(acts), set(native.OPERATIONS), name)
        every = [(name, step) for name in native.DEVICES for step in native.OPERATIONS]
        self.assertEqual(native.missing(every), [])
        for pair in every:  # A step that failed or never ran is named.
            self.assertEqual(native.missing([other for other in every if other != pair]), [pair])

    def test_a_cancelled_move_restores_the_exact_rectangle(self):
        before = (100, 100, 420, 581)
        self.assertTrue(native.ended(before, before, False))
        self.assertTrue(native.ended(before, (130, 100, 450, 581), True))
        for after in ((90, 100, 410, 600), (90, 100, 410, 581), (110, 100, 430, 581), (100, 100, 420, 600),
                      (100, 90, 420, 571)):
            self.assertFalse(native.ended(before, after, False), after)
        for after in (before, (90, 100, 410, 581), (130, 100, 460, 581), (130, 100, 450, 600), (130, 110, 450, 591)):
            self.assertFalse(native.ended(before, after, True), after)

    def test_a_run_that_hangs_leaves_no_program_behind(self):
        code = ('import sys, time, native_input as native\n'
                'child = native.start([sys.executable, "-c", "import time; time.sleep(60)"])\n'
                'print(child.pid, flush=True)\n'
                'native.watchdog(.5)\n'
                'time.sleep(60)\n')
        with subprocess.Popen([sys.executable, '-B', '-c', code], cwd=SCRIPT.parent, stdout=subprocess.PIPE,
                              stderr=subprocess.PIPE, text=True) as run:
            child = int(run.stdout.readline())
            try:
                _, err = run.communicate(timeout=20)  # The child holds the pipes open for as long as it lives.
            except subprocess.TimeoutExpired:
                os.kill(child, signal.SIGTERM)  # On Windows this ends it at once.
                raise
            finally:
                run.kill()
        self.assertEqual(run.returncode, 1, err)
        self.assertIn('STOPPED', err)


if __name__ == '__main__':
    unittest.main()
