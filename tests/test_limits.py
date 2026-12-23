"""Hold the time of a digit and an operator, and what sums leave behind, to tests/limits.json."""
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
from limits_probe import Probe, publish

BUILD = Path(os.environ['IMPOSSIBLE_BUILD'])
LIMITS = json.loads((ROOT / 'tests/limits.json').read_text(encoding='utf-8'))
PARTS = {'picture': ['digit_ms', 'operator_ms'],
         'resources': ['private_bytes_growth', 'handles_growth', 'gdi_growth', 'user_growth']}
MEASURED = {name for names in PARTS.values() for name in names}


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


def steady(measure, limits):
    """A busy computer makes a time longer, so a time is over its limit only when it is in each of three rounds."""
    least = {}
    for _ in range(3):
        least = {name: min(value, least.get(name, value)) for name, value in measure().items()}
        if not over(least, limits):
            break
    return least


class Limits(unittest.TestCase):
    def test_every_limit_is_known(self):
        self.assertEqual(LIMITS.keys(), MEASURED)
        with self.assertRaises(KeyError):
            over({'digit_ms': 1, 'new': 1}, LIMITS)
        self.assertEqual(over(LIMITS, LIMITS), {})
        for name, most in LIMITS.items():
            self.assertEqual(over({**LIMITS, name: most + 1}, LIMITS), {name: (most + 1, most)})

    def test_a_hair_over_a_limit_is_over(self):
        self.assertEqual(over({'digit_ms': 50.04}, LIMITS), {'digit_ms': (50.04, 50)})
        text = (ROOT / 'tests/limits_probe.py').read_text(encoding='utf-8')
        self.assertNotIn('round(statistics', text)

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

    def test_an_operator_counts_with_its_ring_and_its_sum(self):
        """The ring may lie on a key with or without the pointer, but a sum that is not there yet is not seen."""
        for looks, right in (((9, 5), True), ((8, 5), True), ((9, 4), False), ((7, 5), False)):
            probe = Probe.__new__(Probe)
            probe.window, probe.user = None, mock.Mock(**{'GetUpdateRect.return_value': 0})
            probe.settle, probe.send = mock.Mock(), mock.Mock()
            before = iter([1])
            shown = {'ring': looks[0], 'sum': looks[1]}
            probe.look = lambda part, before=before, shown=shown: shown.get(part) or next(before, 2)
            clock = iter(range(1000))
            with self.subTest(looks), mock.patch('limits_probe.time.perf_counter', lambda clock=clock: next(clock)):
                run = lambda: probe.timed('operator', 0, 0, 0, 'readout', [('ring', {8, 9}), ('sum', {5})])
                if right:
                    self.assertLess(run(), 5000)
                else:
                    self.assertRaisesRegex(AssertionError, 'the operator did not show', run)

    def test_a_watch_that_is_held_up_ends_no_program_that_answers(self):
        def ends(asked_then, asked_now):
            probe = Probe.__new__(Probe)
            probe.asked, probe.stopped = asked_then, None
            probe.app = mock.Mock(**{'poll.side_effect': [None, 0]})
            probe.lock = mock.MagicMock()  # Windows runs the watch again only after the probe has gone on.
            probe.lock.__enter__.side_effect = lambda: setattr(probe, 'asked', asked_now)
            with mock.patch('limits_probe.time.perf_counter', lambda: 20), mock.patch('limits_probe.time.sleep'):
                probe.watch()
            return probe.app.kill.called
        self.assertFalse(ends(1, 40))  # another request, asked while the watch stood still
        self.assertFalse(ends(1, None))
        self.assertTrue(ends(1, 1))

    def test_a_result_cut_short_is_refused(self):
        numbers = {'dpi': 144, 'digit_ms': 1, 'operator_ms': 2}
        whole = json.dumps({**numbers, 'done': 'picture'})
        self.assertEqual(result(whole, 'picture'), numbers)
        for size in range(len(whole)):
            with self.assertRaises(ValueError):
                result(whole[:size], 'picture')
        for bad in ({'dpi': 144, 'digit_ms': 1, 'done': 'picture'}, numbers):
            with self.assertRaises(ValueError):
                result(json.dumps(bad), 'picture')

    def test_a_result_that_cannot_be_written_or_removed_is_refused(self):
        numbers = {'dpi': 144, 'digit_ms': 1, 'operator_ms': 2}
        folders, whole = [], {**numbers, 'done': 'picture'}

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
                probe('picture', BUILD / 'Calculator.exe')
            self.assertFalse(Path(folders[0]).exists())
            failing, holds, times = False, [], 3
            with mock.patch.object(shutil, 'rmtree', locked):
                self.assertEqual(probe('picture', BUILD / 'Calculator.exe'), numbers)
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
        fast = {'digit_ms': 1, 'operator_ms': 1}
        rounds = iter([{**fast, name: 51} for name in fast])
        self.assertEqual(over(steady(lambda: next(rounds), LIMITS), LIMITS), {})
        rounds = iter([{**fast, 'digit_ms': 60}, {**fast, 'digit_ms': 51}, {**fast, 'digit_ms': 70}])
        self.assertEqual(over(steady(lambda: next(rounds), LIMITS), LIMITS), {'digit_ms': (51, 50)})

    def test_program(self):
        program = BUILD / 'Calculator.exe'
        found = probe('resources', program)
        found.update(steady(lambda: probe('picture', program), LIMITS))
        print(json.dumps({name: round(value, 1) for name, value in found.items()}), flush=True)
        self.assertEqual(found.keys() - {'dpi'}, MEASURED)
        self.assertEqual(over(found, LIMITS), {})

    def test_planted_faults(self):
        faults = BUILD / 'limit-faults.exe'
        cases = (('readout', 'picture', {'digit_ms', 'operator_ms'}), ('whole', 'picture', {'digit_ms', 'operator_ms'}),
                 ('memory', 'resources', {'private_bytes_growth'}), ('handle', 'resources', {'handles_growth'}),
                 ('objects', 'resources', {'gdi_growth', 'user_growth'}))
        # A fault is far over its limit, so the computer may be busy with two at a time.
        with ThreadPoolExecutor(2) as pool:
            runs = [(fault, caught, pool.submit(probe, what, faults, fault)) for fault, what, caught in cases]
            for fault, caught, run in runs:
                with self.subTest(fault=fault):
                    found = over(run.result(), LIMITS)
                    self.assertLessEqual(caught, found.keys(), found)

    def test_a_program_that_goes_wrong_is_named_and_ended(self):
        cases = (('unringed', 'picture', 'the waiting operator has no ring'),
                 ('same', 'picture', 'two numbers look the same'),
                 ('same', 'resources', 'two numbers look the same'),
                 ('arithmetic', 'resources', 'the sum of action 8 is wrong'),
                 ('never', 'picture', 'Calculator did not show its keys'),
                 ('frozen', 'picture', 'Calculator did not show its keys'),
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

