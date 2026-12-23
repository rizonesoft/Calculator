"""tools/about.py against a GitHub of its own: what it writes, what it refuses and what it puts back."""
import copy
import json
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import about  # noqa: E402

MANIFEST = json.loads((ROOT / 'app.json').read_text(encoding='utf-8'))
WHERE = 'rizonesoft/Calculator'
OLD = {'full_name': WHERE, 'description': 'Old', 'homepage': 'https://old.example/', 'topics': ['gone', 'windows']}


class GitHub:
    def __init__(self, refuse=(), origin=f'https://github.com/{WHERE}.git', name=WHERE):
        self.has = {**copy.deepcopy(OLD), 'full_name': name}
        self.refuse, self.origin, self.writes = list(refuse), origin, 0

    def __call__(self, command, text=None):
        if command[0] == 'git':
            return self.origin + '\n'
        if '-X' not in command:
            return json.dumps(self.has)
        self.writes += 1
        if self.writes in self.refuse:
            raise about.AboutError('gh api -X: refused')
        given = json.loads(text)
        self.has.update({'topics': given['names']} if 'names' in given else given)
        return ''


class About(unittest.TestCase):
    def test_github_follows_and_a_second_run_writes_nothing(self):
        hub = GitHub()
        before, now = about.follow(MANIFEST, hub)
        page = MANIFEST['page']
        self.assertEqual(before, OLD)
        self.assertEqual(now, {'full_name': WHERE, 'description': page['line'], 'homepage': page['address'] or '',
                               'topics': sorted(page['topics'])})  # an old topic and an old address are gone
        self.assertEqual(about.follow(MANIFEST, hub), (now, now))
        self.assertEqual(hub.writes, 2)

    def test_another_repository_gets_nothing(self):
        fork = copy.deepcopy(MANIFEST)
        fork['page']['repository'] = 'https://github.com/somebody/Calculator'
        for manifest, hub in ((MANIFEST, GitHub(origin='git@github.com:somebody/Calculator.git')), (fork, GitHub()),
                              ({**MANIFEST, 'name': 'Sudoku'}, GitHub()), (MANIFEST, GitHub(name='rizonesoft/Moved'))):
            with self.assertRaisesRegex(about.AboutError, 'nothing was changed'):
                about.follow(manifest, hub)
            self.assertEqual(hub.writes, 0)
        about.follow(MANIFEST, GitHub(origin=f'git@github.com:{WHERE}.git'))

    def test_a_refused_part_brings_the_old_values_back(self):
        for refuse in ([1], [2]):
            hub = GitHub(refuse)
            with self.assertRaisesRegex(about.AboutError, 'refused; the old values are back'):
                about.follow(MANIFEST, hub)
            self.assertEqual(hub.has, OLD)
        with self.assertRaisesRegex(about.AboutError, 'NOT all back: .*gone'):
            about.follow(MANIFEST, GitHub([2, 3]))


if __name__ == '__main__':
    unittest.main()
