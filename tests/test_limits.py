"""Hold the speed and the resource use of the real program to tests/limits.json."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'tests')]
import check_native as native
from limits_probe import Probe, publish, start_time

BUILD = Path(os.environ['IMPOSSIBLE_BUILD'])
LIMITS = json.loads((ROOT / 'tests/limits.json').read_text(encoding='utf-8'))
PARTS = {'start': ['start_ms'], 'idle': ['idle_cpu_ms'], 'picture': ['hover_ms', 'press_ms', 'digit_ms', 'operator_ms'],
         'resources': ['private_bytes', 'private_bytes_growth', 'handles_growth', 'gdi_growth', 'user_growth']}
MEASURED = {'program_bytes', *(name for names in PARTS.values() for name in names)}


class Fault(Exception):
    """What the probe saw the program do wrong, and after how many seconds it had ended the program."""


def probe(what, *command):
    python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
    temp = Path(tempfile.mkdtemp(prefix='limits ', dir=native.capture_temp()))
    try:
        out = temp / 'found.json'
        try:
            native.launch([python, '-I', native.windows_path(ROOT / 'tests/limits_probe.py'), native.windows_path(out),
                           what, native.windows_path(command[0]), *command[1:]], True, 120)
        except ValueError:
            if out.is_file():
                found = json.loads(out.read_text(encoding='utf-8'))
                if 'fault' in found:
                    raise Fault(found['fault'], found['seconds']) from None
            raise
        return result(out.read_text(encoding='utf-8'), what)
    finally:
        remove(temp)


def remove(folder, seconds=5):
    """Something may still hold a file for a moment. A folder that stays is a fault."""
    end = time.monotonic() + seconds
    while True:
        try:
            return shutil.rmtree(folder)
        except OSError:
            if time.monotonic() > end:
                raise
            time.sleep(.05)


def result(text, what):
    """The numbers of a probe that came to its end. Anything cut short is a fault."""
    found = json.loads(text)
    names = {'dpi', *(name for part in what.split(',') for name in PARTS[part])}
    if found.pop('done', None) != what or found.keys() != names:
        raise ValueError(f'incomplete result for {what}: {text}')
    return found


def over(found, limits):
    """Name what is over its limit. A number without a limit and a limit without a number are faults too."""
    names = found.keys() - {'dpi'}
    unknown = sorted(names - limits.keys())
    if unknown:
        raise KeyError(f'no limit for {", ".join(unknown)}')
    return {name: (found[name], limits[name]) for name in sorted(names) if found[name] > limits[name]}


def pixels(dpi):
    return round(320 * dpi / 96) * round(481 * dpi / 96)


def at_150(found):
    """The memory limit was measured at 150 percent. The window and its background take 4 bytes for each pixel, so at
    another scale that difference is taken out before the comparison."""
    if 'private_bytes' not in found:
        return found
    return {**found, 'private_bytes': found['private_bytes'] - 8 * (pixels(found['dpi']) - pixels(144))}


def steady(measure, limits):
    """A busy computer makes a time longer, so a time is over its limit only when it is in each of three rounds. Work in
    an idle window is no such time: the probe has given it three spans of its own, so once over stays over."""
    least = {}
    for _ in range(3):
        least = {name: (max if name == 'idle_cpu_ms' else min)(value, least.get(name, value))
                 for name, value in measure().items()}
        if not over(least, limits):
            break
    return least


class Limits(unittest.TestCase):
    def test_every_limit_is_known(self):
        self.assertEqual(LIMITS.keys(), MEASURED)
        with self.assertRaises(KeyError):
            over({'hover_ms': 1, 'new': 1}, LIMITS)
        self.assertEqual(over(LIMITS, LIMITS), {})
        for name, most in LIMITS.items():
            self.assertEqual(over({**LIMITS, name: most + 1}, LIMITS), {name: (most + 1, most)})

    def test_a_hair_over_a_limit_is_over(self):
        self.assertEqual(over({'hover_ms': 50.04}, LIMITS), {'hover_ms': (50.04, 50)})
        text = (ROOT / 'tests/limits_probe.py').read_text(encoding='utf-8')
        self.assertNotIn('round(statistics', text)

    def test_the_memory_limit_follows_the_scale(self):
        most = LIMITS['private_bytes']
        self.assertEqual(at_150({'dpi': 144, 'private_bytes': most})['private_bytes'], most)
        large = most + 8 * (960 * 1443 - 480 * 722)
        for more, wrong in ((0, {}), (1, {'private_bytes': (most + 1, most)})):
            self.assertEqual(over(at_150({'dpi': 288, 'private_bytes': large + more}), LIMITS), wrong)

    def test_a_picture_counts_from_when_it_is_seen(self):
        """A readout that shows only at the third look takes until that look, though the program had answered before."""
        clock, looks = [0], iter([1, 1, 1, 2])

        def look(_):
            clock[0] += .04
            return next(looks)

        probe = Probe.__new__(Probe)
        probe.window, probe.user = None, mock.Mock(**{'GetUpdateRect.return_value': 0})
        probe.settle, probe.send, probe.look = mock.Mock(), mock.Mock(), look
        with mock.patch('limits_probe.time.perf_counter', lambda: clock[0]):
            self.assertAlmostEqual(probe.timed('digit', 0, 0, 0, 'readout'), 120)

    def test_a_result_cut_short_is_refused(self):
        whole = json.dumps({'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0, 'done': 'start,idle'})
        self.assertEqual(result(whole, 'start,idle'), {'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0})
        for size in range(len(whole)):
            with self.assertRaises(ValueError):
                result(whole[:size], 'start,idle')
        for bad in ({'dpi': 144, 'start_ms': 1, 'done': 'start,idle'}, {'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0}):
            with self.assertRaises(ValueError):
                result(json.dumps(bad), 'start,idle')

    def test_a_result_that_cannot_be_written_or_removed_is_refused(self):
        folders, whole = [], {'dpi': 144, 'start_ms': 1, 'done': 'start'}

        def launch(command, *_):
            out = next(Path(folder) / 'found.json' for folder in folders)
            out.write_text(json.dumps(whole), encoding='utf-8')
            if failing:
                raise ValueError('capture exited 1')

        def folder(*args, make=tempfile.mkdtemp, **options):
            folders.insert(0, make(*args, **options))
            return folders[0]

        def locked(path, remove=shutil.rmtree):
            holds.append(path)
            if len(holds) <= times:
                raise PermissionError('in use')
            remove(path)

        with mock.patch.object(native, 'launch', launch), mock.patch.object(tempfile, 'mkdtemp', folder):
            failing = True
            with self.assertRaisesRegex(ValueError, 'capture exited 1'):
                probe('start', BUILD / 'Calculator.exe')
            self.assertFalse(Path(folders[0]).exists())
            failing, holds, times = False, [], 3
            with mock.patch.object(shutil, 'rmtree', locked):
                self.assertEqual(probe('start', BUILD / 'Calculator.exe'), {'dpi': 144, 'start_ms': 1})
                self.assertFalse(Path(folders[0]).exists())
                times = 10 ** 9
                with self.assertRaises(PermissionError):
                    remove(Path(folder(prefix='limits ')), .2)
            shutil.rmtree(folders[0])
        for step in ('write', '__exit__'):
            stream = mock.MagicMock()
            stream.__enter__.return_value = stream
            stream.__exit__.return_value = False
            getattr(stream, step).side_effect = OSError('no space')
            with mock.patch('builtins.open', return_value=stream), self.assertRaisesRegex(OSError, 'no space'):
                publish('found.json', whole)

    def test_a_time_fails_only_in_three_rounds(self):
        fast = {'hover_ms': 1, 'press_ms': 1, 'digit_ms': 1}
        rounds = iter([{**fast, name: 51} for name in fast])
        self.assertEqual(over(steady(lambda: next(rounds), LIMITS), LIMITS), {})
        rounds = iter([{**fast, 'press_ms': 60}, {**fast, 'press_ms': 51}, {**fast, 'press_ms': 70}])
        self.assertEqual(over(steady(lambda: next(rounds), LIMITS), LIMITS), {'press_ms': (51, 50)})

    def test_an_idle_window_that_works_is_not_measured_away(self):
        quiet = {'idle_cpu_ms': 0, 'hover_ms': 1}
        rounds = iter([{'idle_cpu_ms': 15.6, 'hover_ms': 60}, quiet, quiet])
        self.assertEqual(over(steady(lambda: next(rounds), LIMITS), LIMITS), {'idle_cpu_ms': (15.6, 0)})

    def test_a_start_that_waits_for_the_computer_counts_its_work(self):
        self.assertEqual(start_time(1500, 230, .1), 230)
        self.assertEqual(start_time(600, 230, .5), 600)  # A quiet computer is no excuse.
        self.assertEqual(start_time(1500, 700, .1), 700)

    def test_program(self):
        program = BUILD / 'Calculator.exe'
        found = probe('resources', program)
        found.update(steady(lambda: probe('start,idle,picture', program), LIMITS))
        found['program_bytes'] = (BUILD / 'Calculator.exe').stat().st_size
        print(json.dumps({name: round(value, 1) for name, value in found.items()}), flush=True)
        self.assertEqual(found.keys() - {'dpi'}, MEASURED)
        self.assertEqual(over(at_150(found), LIMITS), {})

    def test_planted_faults(self):
        faults = BUILD / 'limit-faults.exe'
        cases = (('delay', 'start', {'start_ms'}), ('background', 'start', {'start_ms'}),
                 ('readout', 'picture', {'digit_ms'}), ('timer', 'idle', {'idle_cpu_ms'}),
                 ('whole', 'picture', {'hover_ms', 'press_ms', 'digit_ms', 'operator_ms'}),
                 ('memory', 'resources', {'private_bytes_growth'}), ('handle', 'resources', {'handles_growth'}),
                 ('objects', 'resources', {'gdi_growth', 'user_growth'}))
        # A fault is far over its limit, so the computer may be busy with two at a time.
        with ThreadPoolExecutor(2) as pool:
            runs = [(fault, caught, pool.submit(probe, what, faults, fault)) for fault, what, caught in cases]
            for fault, caught, run in runs:
                with self.subTest(fault=fault):
                    found = over(at_150(run.result()), LIMITS)
                    self.assertLessEqual(caught, found.keys(), found)

    def test_a_program_that_goes_wrong_is_named_and_ended(self):
        cases = (('unringed', 'picture', 'the waiting operator has no ring'),
                 ('arithmetic', 'resources', 'the sum of action 8 is wrong'),
                 ('never', 'start', 'Calculator did not show its keys'),
                 ('frozen', 'start', 'Calculator did not show its keys'),
                 ('x-stops', 'picture', 'Calculator stopped answering'),
                 ('picture-stops', 'picture', 'Calculator stopped answering'))
        faults = BUILD / 'limit-faults.exe'
        with ThreadPoolExecutor(2) as pool:
            runs = [(fault, seen, pool.submit(probe, what, faults, fault)) for fault, what, seen in cases]
            for fault, seen, run in runs:
                with self.subTest(fault=fault):
                    with self.assertRaises(Fault) as caught:
                        run.result()
                    self.assertEqual(caught.exception.args[0], seen)
                    self.assertLess(caught.exception.args[1], 30)
        tasks = ['tasklist.exe', '/fi', 'imagename eq limit-faults.exe', '/fo', 'csv', '/nh']
        self.assertNotIn('limit-faults', subprocess.run(tasks, capture_output=True, text=True, timeout=30).stdout)

    def test_the_probe_finds_the_keys_with_larger_text(self):
        found = probe('picture,resources', BUILD / 'limit-faults.exe', 'enlarged')
        self.assertEqual(found['handles_growth'], 0)

    def test_a_key_held_elsewhere_changes_no_sum(self):
        """Another program's Shift, held while Calculator starts, once made Escape do nothing for the whole run."""
        found = probe('resources', BUILD / 'limit-faults.exe', 'key')
        self.assertEqual(found['handles_growth'], 0)

