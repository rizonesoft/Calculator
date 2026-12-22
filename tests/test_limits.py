"""Hold the speed and the resource use of the real program to tests/limits.json."""
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_native as native

BUILD = Path(os.environ['IMPOSSIBLE_BUILD'])
LIMITS = json.loads((ROOT / 'tests/limits.json').read_text(encoding='utf-8'))
PARTS = {'start': ['start_ms'], 'idle': ['idle_cpu_ms'], 'picture': ['hover_ms', 'press_ms', 'digit_ms', 'operator_ms'],
         'resources': ['private_bytes', 'private_bytes_growth', 'handles_growth', 'gdi_growth', 'user_growth']}
MEASURED = {'program_bytes', *(name for names in PARTS.values() for name in names)}


def probe(what, *command):
    python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
    with tempfile.TemporaryDirectory(prefix='limits ', dir=native.capture_temp()) as temp:
        out = Path(temp) / 'found.json'
        native.launch([python, '-I', native.windows_path(ROOT / 'tests/limits_probe.py'), native.windows_path(out),
                       what, native.windows_path(command[0]), *command[1:]], True, 120)
        return result(out.read_text(encoding='utf-8'), what)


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


class Limits(unittest.TestCase):
    def test_every_limit_is_known(self):
        self.assertEqual(LIMITS.keys(), MEASURED)
        with self.assertRaises(KeyError):
            over({'hover_ms': 1, 'new': 1}, LIMITS)
        self.assertEqual(over(LIMITS, LIMITS), {})
        for name, most in LIMITS.items():
            self.assertEqual(over({**LIMITS, name: most + 1}, LIMITS), {name: (most + 1, most)})

    def test_a_result_cut_short_is_refused(self):
        whole = json.dumps({'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0, 'done': 'start,idle'})
        self.assertEqual(result(whole, 'start,idle'), {'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0})
        for size in range(len(whole)):
            with self.assertRaises(ValueError):
                result(whole[:size], 'start,idle')
        for bad in ({'dpi': 144, 'start_ms': 1, 'done': 'start,idle'}, {'dpi': 144, 'start_ms': 1, 'idle_cpu_ms': 0}):
            with self.assertRaises(ValueError):
                result(json.dumps(bad), 'start,idle')

    def test_program(self):
        program = BUILD / 'Calculator.exe'
        found = probe('resources', program)
        # A busy computer makes a time longer, so a time is over its limit only when it is in three rounds.
        for _ in range(3):
            found.update(probe('start,idle,picture', program))
            if not over(found, LIMITS).keys() & {name for part in ('start', 'idle', 'picture') for name in PARTS[part]}:
                break
        found['program_bytes'] = (BUILD / 'Calculator.exe').stat().st_size
        print(json.dumps(found), flush=True)
        self.assertEqual(found.keys() - {'dpi'}, MEASURED)
        self.assertEqual(over(found, LIMITS), {})

    def test_planted_faults(self):
        faults = BUILD / 'limit-faults.exe'
        cases = (('delay', 'start', {'start_ms'}), ('timer', 'idle', {'idle_cpu_ms'}),
                 ('whole', 'picture', {'hover_ms', 'press_ms', 'digit_ms', 'operator_ms'}),
                 ('memory', 'resources', {'private_bytes_growth'}), ('handle', 'resources', {'handles_growth'}),
                 ('objects', 'resources', {'gdi_growth', 'user_growth'}))
        # A fault is far over its limit, so the computer may be busy with two at a time.
        with ThreadPoolExecutor(2) as pool:
            runs = [(fault, caught, pool.submit(probe, what, faults, fault)) for fault, what, caught in cases]
            for fault, caught, run in runs:
                with self.subTest(fault=fault):
                    found = over(run.result(), LIMITS)
                    self.assertLessEqual(caught, found.keys(), found)

    def test_a_program_that_does_not_answer_is_ended(self):
        cases = (('readout', 'picture'), ('never', 'start'), ('x-stops', 'picture'))
        with ThreadPoolExecutor(2) as pool:
            runs = [(fault, pool.submit(self.ended, fault, what)) for fault, what in cases]
            for fault, run in runs:
                with self.subTest(fault=fault):
                    self.assertLess(run.result(), 30 + native.STARTUP)
        tasks = ['tasklist.exe', '/fi', 'imagename eq limit-faults.exe', '/fo', 'csv', '/nh']
        self.assertNotIn('limit-faults', subprocess.run(tasks, capture_output=True, text=True, timeout=30).stdout)

    def ended(self, fault, what):
        start = time.monotonic()
        with self.assertRaises(ValueError):  # The probe itself fails, before its time is over.
            probe(what, BUILD / 'limit-faults.exe', fault)
        return time.monotonic() - start
