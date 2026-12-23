"""Hold what the public pages say to the files behind them.

The SDK's tools/program_pages.py holds the parts that it writes itself.
"""
import hashlib
from pathlib import Path
import posixpath
import json
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
GUIDE = sorted(path.relative_to(ROOT).as_posix() for path in (ROOT / 'docs/guide').glob('*.md'))
PAGES = ['README.md', 'docs/building.md', 'docs/performance.md', *GUIDE]
NAMED = {'27': 'Esc', '8': 'Backspace', '127': 'Delete', 'PAD_F9': 'F9',
         "'='": 'Enter or =', "'.'": '. or your decimal sign'}
WINDOW = {  # keys of docs/guide/keys.md and the words of src/standard.c that make them work
    'Alt+1': "e->key >= '1' && e->key <= '4') "
             "return calculator_switch(window, (Page)(e->key - '1'))",
    'Tab, Shift+Tab': 'e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)',
    'Arrow keys': 'e->key >= 37 && e->key <= 40)\n            return move_key',
    'Enter, Space': '(e->key == 13 || e->key == 32) && a->focus != NO_CONTROL',
    'Ctrl+C': "e->key == 'C'", 'Ctrl+V': "e->key == 'V'",
    'Left, Right': 'a->overflow &&', 'Home, End': 'e->key == 36 || e->key == 35'}
SECTIONS = {'Standard': 11, 'History': 15, 'Scientific': 16, 'Programmer': 17, 'Converter': 18, 'Date calculation': 19,
            'Settings': 20, 'Keep on top': 21}  # of the plan that builds the pages

# The lines of build.yml that take the SDK's commit out of sdk.json. Nothing else may name the commit to check out.
PINNED = ("""          commit = json.load(open("Calculator/sdk.json", encoding="utf-8"))["commit"]
          if not isinstance(commit, str) or not re.fullmatch(r"[0-9a-f]{40}", commit):
              sys.exit("sdk.json: the commit is not a full hash")
          with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
              print(f"commit={commit}", file=out)
""", """          commit="$(python3 -c 'import json; print(json.load(open("Calculator/sdk.json", encoding="utf-8"))["commit"])')"
          [[ "$commit" =~ ^[0-9a-f]{40}$ ]] || { echo "sdk.json: the commit is not a full hash" >&2; exit 1; }
          echo "commit=$commit" >> "$GITHUB_OUTPUT"
""")

def read(name):
    return (ROOT / name).read_text(encoding='utf-8')


def broken(text, folder, files):
    """The links to files that Git does not keep in this project under exactly that name, as GitHub looks for them."""
    links = re.findall(r'\]\(([^)\s]+)\)', text) + re.findall(r'(?:src|srcset|href)="([^"]+)"', text)
    local = [link for link in links if not re.match(r'https?:|#', link)]
    return [link for link in local if posixpath.normpath(posixpath.join(folder, link.split('#')[0])) not in files]


def wrong_pages(text, plan):
    """The pages without a row or a section, and those whose state is not that of their section in the plan."""
    rows = dict(re.findall(r'^\| ([A-Z][\w ]+) \| (\S+) \|', text, re.M))
    done = {int(n) for n in re.findall(r'^\| \d+ \| §(\d+) \|.*\| \[x\] \|', plan, re.M)}
    return sorted(page for page in rows.keys() | SECTIONS.keys()
                  if page not in rows or page not in SECTIONS or (rows[page] == '✅') != (SECTIONS[page] in done))


def buttons(source):
    """The keys of the Standard page by label, as engine/layout.c has them."""
    keys = {}
    for label, code in re.findall(r'\bS\("([^"]+)", (CTRL\(\'.\'\)|\S+), \w+\)', source):
        control = re.fullmatch(r"CTRL\('(.)'\)", code)
        keys[label] = f'Ctrl+{control[1]}' if control else NAMED.get(code, code.strip("'"))
    return keys


def told(text):
    """What docs/guide/keys.md says: the keys of the buttons, and those of the window."""
    pairs = re.findall(r'^\| ([^|]+) \| ([^|]+) \|$', text, re.M)
    keys = {label[1:-1]: key for key, label in pairs if re.fullmatch('`[^`]+`', label)}
    if ('0 to 9', '`0` to `9`') in pairs:
        keys.update({digit: digit for digit in '0123456789'})
    return keys, {key for key, does in pairs if '`' not in does and key not in ('Keyboard', '---')}


class Public(unittest.TestCase):
    def test_every_link_is_a_file_that_git_keeps(self):
        listed = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '--cached', '--others', '--exclude-standard'],
                                capture_output=True, text=True, encoding='utf-8', timeout=30, check=True)
        files = set(listed.stdout.splitlines())
        for page in PAGES:
            with self.subTest(page):
                self.assertEqual(broken(read(page), posixpath.dirname(page), files), [])
                self.assertEqual(broken(read(page).replace('\n', '\r\n'), posixpath.dirname(page), files), [])
        bad = '[](docs/none.md) [](../SDK/README.md) [](Docs/building.md) [](docs/building.md#x) <img src="none.png">'
        self.assertEqual(broken(bad, '', files), ['docs/none.md', '../SDK/README.md', 'Docs/building.md', 'none.png'])

    def test_the_build_badge_follows_a_workflow_on_main(self):
        name = re.search(r'actions/workflows/([\w-]+\.yml)/badge\.svg\?branch=main', read('README.md')).group(1)
        workflow = read(f'.github/workflows/{name}')
        self.assertIn('\non:\n  push:\n  pull_request:\n', workflow)  # each branch, not main alone
        self.assertIn('run: python SDK/tools/app_build.py Calculator', workflow)
        self.assertIn(f'`.github/workflows/{name}`', read('docs/building.md'))

    def test_every_page_that_works_has_a_picture(self):
        def missing(text, page):
            works = re.findall(r'^\| ([^|]+) \| ✅ \|', text, re.M)
            self.assertTrue(works)
            named = [shot['name'] for shot in page['screenshots']]
            return [name for name in works if name.lower().replace(' ', '-') not in named]
        text, page = read('README.md'), json.loads(read('app.json'))['page']
        self.assertEqual(missing(text, page), [])
        self.assertEqual(missing(text.replace('| Scientific | 🚧 |', '| Scientific | ✅ |'), page), ['Scientific'])
        self.assertEqual(missing(text, {'screenshots': []}), ['Standard'])

    def test_the_build_on_github_keeps_its_bounds(self):
        def loose(text):
            sdk = re.findall(r'repository: rizonesoft/ImpossibleSDK\n\s+ref: (.*)', text)
            jobs = re.split(r'\n  (?=[\w-]+:\n)', text.split('\njobs:\n')[1])
            machines = [re.findall(r'\n    runs-on: (windows|ubuntu)-latest\n', job) for job in jobs]
            wrong = {'writes': len(re.findall(r'\bwrite\b|write-all', text)) > 0, 'a secret': 'secrets.' in text,
                     'pull_request_target': 'pull_request_target' in text, 
                     'rights': ('\npermissions:\n  contents: read\n' not in text
                                or text.count('permissions:') != 1),
                     'machine': not all(map(len, machines)) or text.count('runs-on') != len(jobs),
                     'branches': '\non:\n  push:\n  pull_request:\n' not in text,
                     'another SDK': (sdk != ['${{ steps.sdk.outputs.commit }}'] * 2 or text.count('GITHUB_OUTPUT') != 2
                                     or any(text.count(line) != 1 for line in PINNED))}
            return [name for name, found in wrong.items() if found]
        text = read('.github/workflows/build.yml')
        self.assertEqual(loose(text), [])
        for right, wrong, name in (('contents: read', 'contents: write', 'writes'),
                                   ('fetch-depth: 0', 'token: ${{ secrets.KEY }}', 'a secret'),
                                   ('pull_request:', 'pull_request_target:', 'pull_request_target'),
                                   ('ubuntu-latest', 'self-hosted', 'machine'),
                                   ('\n  sanitizers:', '\n  own:\n    runs-on:\n      - own\n  sanitizers:', 'machine'),
                                   ('  push:\n', '  push:\n    branches: [main]\n', 'branches'),
                                   ('echo "commit=$commit"', f'echo "commit={"0" * 40}"', 'another SDK'),
                                   ('commit = json.load', 'commit = "0" * 40 or json.load', 'another SDK'),
                                   ('ref: ${{ steps.sdk.outputs.commit }}', 'ref: main', 'another SDK')):
            self.assertIn(name, loose(text.replace(right, wrong)))

    def test_every_page_has_the_state_of_its_section(self):
        text, plan = read('README.md'), read('todo/01-calculator/TODO-02-windows-11-design.md')
        self.assertEqual(wrong_pages(text, plan), [])
        self.assertEqual(wrong_pages(text.replace('| Settings | 📋', '| Settings | ✅'), plan), ['Settings'])
        self.assertEqual(wrong_pages(text.replace('| History |', '| Past |'), plan), ['History', 'Past'])
        later = re.sub(r'(\| 16 \| §16 \|.*\|) \[ \] \|', r'\1 [x] |', plan)
        self.assertEqual(wrong_pages(text, later), ['Scientific'])  # The page falls behind when a section is done.
        shown = re.findall(r'_PAGE\] = \{"[^"]+", "([^"]+)"', read('src/window.c'))
        self.assertLessEqual({*shown}, SECTIONS.keys())

    def test_the_guide_names_every_key(self):
        text, layout, window = (read(name) for name in ('docs/guide/keys.md', 'engine/layout.c', 'src/standard.c'))
        keys, others = told(text)
        self.assertEqual(len(keys), 29)
        self.assertEqual(keys, buttons(layout))
        self.assertNotEqual(keys, buttons(layout.replace('CTRL(\'M\'), MS', 'CTRL(\'S\'), MS')))
        self.assertNotEqual(told(text.replace('| F9 |', '| F8 |'))[0], buttons(layout))
        self.assertEqual(others, WINDOW.keys() | {'Alt+2', 'Alt+3', 'Alt+4'})
        self.assertEqual([key for key, words in WINDOW.items() if words not in window], [])

    def test_every_guide_can_be_reached(self):
        self.assertEqual([page for page in GUIDE if f']({page})' not in read('README.md')], [])

    def test_a_person_can_build_it(self):
        text = read('README.md')
        for words in ('](docs/building.md)', 'Pillow', 'NumPy'):
            self.assertIn(words, text)

    def test_the_pictures_are_those_of_brand(self):
        text = read('identity/README.md')
        commit = re.search(r'Impossible Brand at commit ([0-9a-f]{40})', text).group(1)
        sums = dict(re.findall(r'^\| `identity/([\w-]+\.png)` \| `([0-9a-f]{64})` \|', text, re.M))
        pictures = {path.name for path in (ROOT / 'identity').glob('*.png')}
        self.assertEqual(sums.keys(), pictures - {'icon-64.png', 'icon-256.png'})
        for name, digest in sums.items():
            picture = (ROOT / 'identity' / name).read_bytes()
            self.assertEqual(hashlib.sha256(picture).hexdigest(), digest, name)
            found = subprocess.run(['git', '-C', str(ROOT.parent / 'Brand'), 'show',
                                    f'{commit}:identity/programs/calculator/{name}'], capture_output=True, timeout=30)
            if found.returncode == 0:  # Only where Brand is beside this folder.
                self.assertEqual(found.stdout, picture, name)


if __name__ == '__main__':
    unittest.main()
