"""tools/about.py against a GitHub of its own: what it writes, what it refuses and what it puts back."""
import copy
import json
from pathlib import Path
import signal
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import about  # noqa: E402
import check_native as native  # noqa: E402

MANIFEST = json.loads((ROOT / 'app.json').read_text(encoding='utf-8'))
WHERE = 'rizonesoft/Calculator'
OLD = {'full_name': WHERE, 'description': 'Old', 'homepage': 'https://old.example', 'topics': ['gone', 'windows']}


class GitHub:
    """It keeps what it is given. A write in `faults` fails with that error, before the change or, if late, after it."""
    def __init__(self, faults=None, late=False, origin=f'https://github.com/{WHERE}.git', name=WHERE):
        self.has = {**copy.deepcopy(OLD), 'full_name': name}
        self.faults, self.late, self.origin, self.writes = faults or {}, late, origin, 0

    def __call__(self, command, text=None):
        if command[0] == 'git':
            return self.origin + '\n'
        if '-X' not in command:
            return json.dumps(self.has)
        self.writes += 1
        fault = self.faults.get(self.writes)
        if fault and not self.late:
            self.fail(fault)
        given = json.loads(text)
        self.has.update({'topics': given['names']} if 'names' in given else given)
        if fault:
            self.fail(fault)
        return ''

    @staticmethod
    def fail(fault):
        if isinstance(fault, signal.Signals):
            signal.raise_signal(fault)  # as another program ends this one
        else:
            raise fault


class About(unittest.TestCase):
    def test_github_follows_and_a_second_run_writes_nothing(self):
        hub = GitHub()
        before, now = about.follow(MANIFEST, hub)
        page = MANIFEST['page']
        self.assertEqual(before, OLD)
        self.assertEqual(now, {'full_name': WHERE, 'description': page['line'],
                               'homepage': (page['address'] or '').rstrip('/'), 'topics': sorted(page['topics'])})  # nothing old is left
        self.assertEqual(about.follow(MANIFEST, hub), (now, now))
        self.assertEqual(hub.writes, 2)
        there = copy.deepcopy(MANIFEST)  # GitHub may leave out the last stroke of an address
        there['page']['address'] = 'https://another.example/'
        about.follow(there, hub)
        hub.has['homepage'] = 'https://another.example'
        about.follow(there, hub)
        self.assertEqual(hub.writes, 4)

    def test_another_repository_gets_nothing(self):
        fork = copy.deepcopy(MANIFEST)
        fork['page']['repository'] = 'https://github.com/somebody/Calculator'
        whole = GitHub(origin='https://github.com/somebody/Calculator', name='somebody/Calculator')
        secret = 'https://me:word@elsewhere.example/rizonesoft/Calculator.git'
        for manifest, hub in ((MANIFEST, GitHub(origin='git@github.com:somebody/Calculator.git')), (fork, GitHub()),
                              (fork, whole), (MANIFEST, GitHub(origin=f'{WHERE}.git')),
                              (MANIFEST, GitHub(origin=secret)), (MANIFEST, GitHub(name='rizonesoft/Moved'))):
            with self.subTest(hub.origin), self.assertRaisesRegex(about.AboutError, 'nothing was changed') as caught:
                about.follow(manifest, hub)
            self.assertEqual(hub.writes, 0)
            self.assertNotIn('word', str(caught.exception))
        about.follow(MANIFEST, GitHub(origin=f'git@github.com:{WHERE}.git'))

    def test_what_stops_halfway_brings_the_old_values_back(self):
        for write in (1, 2):
            for late in (False, True):
                for fault in (about.AboutError('refused'), KeyboardInterrupt(), OSError('gh does not start')):
                    hub = GitHub({write: fault}, late)
                    with self.subTest(write=write, late=late, fault=repr(fault)), \
                         self.assertRaisesRegex(about.AboutError, '; the old values are back'):
                        about.follow(MANIFEST, hub)
                    self.assertEqual(hub.has, OLD)
        usual = signal.getsignal(signal.SIGTERM)
        ends = [getattr(signal, name) for name in ('SIGINT', 'SIGTERM', 'SIGHUP', 'SIGBREAK') if hasattr(signal, name)]
        for first in ends:
            for write in (1, 2):
                for late in (False, True):
                    seen, hub = [], GitHub({write: first, write + 1: signal.SIGTERM, write + 2: signal.SIGINT}, late)
                    with self.subTest(first.name, write=write, late=late), \
                         self.assertRaisesRegex(about.AboutError, f'{first.name}; the old values are back'):
                        about.follow(MANIFEST, hub, seen.append)
                    self.assertEqual((hub.has, seen, hub.writes), (OLD, [OLD], write + 2))  # asked again, it still ends
        self.assertIs(signal.getsignal(signal.SIGTERM), usual)
        with self.assertRaisesRegex(about.AboutError, 'NOT all back: .*gone'):
            about.follow(MANIFEST, GitHub({2: about.AboutError('refused'), 3: KeyboardInterrupt()}))


class LiveCheck(unittest.TestCase):
    """The SDK compares GitHub with app.json. Each difference has a name of its own, and no answer is no difference."""
    def test_each_difference_is_named(self):
        sys.path.insert(0, str(native.sdk_tools()))
        try:
            import program_pages
        finally:
            sys.path.pop(0)
        fact = program_pages.facts(ROOT)
        right = {'description': fact['line'], 'homepage': (fact['address'] or '').rstrip('/'), 'topics': fact['topics']}

        def compared(status=200, **other):
            answer = json.dumps({**right, **other}).encode()
            return program_pages.about(fact, lambda url, token=None: (status, answer))
        self.assertEqual(compared(), ([], []))
        self.assertEqual(compared(homepage=right['homepage'] + '/' if right['homepage'] else None), ([], []))
        for name, value in (('description', 'Other'), ('homepage', 'https://other.example'), ('topics', ['other'])):
            old, unknown = compared(**{name: value})
            self.assertEqual((len(old), unknown), (1, []))
            self.assertIn(f'the {name} of {WHERE} on GitHub is', old[0])
        self.assertEqual([len(part) for part in compared(status=0)], [0, 1])


if __name__ == '__main__':
    unittest.main()
