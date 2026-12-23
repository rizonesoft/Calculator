"""Hold what the public pages say to the files behind them.

The SDK's tools/program_pages.py holds the parts that it writes itself.
"""
import hashlib
from pathlib import Path
import posixpath
import json
import re
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).parent))
import guide_fixture as FIXTURE

ROOT = Path(__file__).resolve().parents[1]
GUIDE = [f'docs/guide/{name}.md' for name in ('standard', 'keys', 'files', 'accessibility')]
PAGES = ['README.md', 'docs/building.md', 'docs/performance.md', *GUIDE]
WINDOW = {  # keys of docs/guide/keys.md and the words of src/standard.c that make them work
    'Alt+1': "e->key >= '1' && e->key <= '4') "
             "return calculator_switch(window, (Page)(e->key - '1'))",
    'Tab, Shift+Tab': 'e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)',
    'Arrow keys': 'e->key >= 37 && e->key <= 40)\n            return move_key',
    'Enter, Space': '(e->key == 13 || e->key == 32) && a->focus != NO_CONTROL',
    'Ctrl+C': "e->key == 'C'", 'Ctrl+V': "e->key == 'V'",
    'Left, Right': 'a->overflow &&', 'Home, End': 'e->key == 36 || e->key == 35',
    'Menu key, Shift+F10': 'im_menu_context_key(&input);\n    if (key && a->focus != RESULT) return false',
    'Alt+H': "e->key != 'H' || !calculator_enabled(a, HISTORY)"}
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
    links += re.findall(r'^\[[^\]]+\]: *<?([^\s>]+)', text, re.M)
    local = [link for link in links if not re.match(r'https?:|#', link)]
    return [link for link in local if posixpath.normpath(posixpath.join(folder, link.split('#')[0])) not in files]


def wrong_pages(text, plan):
    """The pages without a row or a section, and those whose state is not that of their section in the plan."""
    rows = dict(re.findall(r'^\| ([A-Z][\w ]+) \| (\S+) \|', text, re.M))
    done = {int(n) for n in re.findall(r'^\| \d+ \| §(\d+) \|.*\| \[x\] \|', plan, re.M)}
    return sorted(page for page in rows.keys() | SECTIONS.keys()
                  if page not in rows or page not in SECTIONS or (rows[page] == '✅') != (SECTIONS[page] in done))


def unfinished(text, plan):
    """The sections that a guide calls unfinished and that are done, have another name or are not there."""
    wrong = []
    for number, title in re.findall(r'\[section (\d+), ([^\]]+)\]\([^)]*TODO-02[^)]*\)', text):
        if not re.search(rf'^\| \d+ \| §{number} \| {re.escape(title)} \|.*\| \[ \] \|$', plan, re.M):
            wrong.append(f'{number}, {title}')
    return wrong


class Public(unittest.TestCase):
    def test_every_link_is_a_file_that_git_keeps(self):
        listed = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '--cached', '--others', '--exclude-standard'],
                                capture_output=True, text=True, encoding='utf-8', timeout=30, check=True)
        files = set(listed.stdout.splitlines())
        for page in PAGES:
            with self.subTest(page):
                self.assertEqual(broken(read(page), posixpath.dirname(page), files), [])
                self.assertEqual(broken(read(page).replace('\n', '\r\n'), posixpath.dirname(page), files), [])
        bad = ('[](docs/none.md) [](../SDK/README.md) [](Docs/building.md) [](docs/building.md#x) '
               '<img src="none.png">\n[one]: ../../outside.md\n')
        self.assertEqual(broken(bad, '', files), ['docs/none.md', '../SDK/README.md', 'Docs/building.md', 'none.png',
                                                  '../../outside.md'])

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
        """tests/engine_tests.c presses every key of the buttons. Here are those of the window."""
        text, source = read('docs/guide/keys.md'), read('src/standard.c') + read('src/clipboard.c')
        named = {key for key, _ in FIXTURE.tables(text)[0]['Keyboard', 'What it does']}
        self.assertEqual(named, WINDOW.keys() | {'Alt+2', 'Alt+3', 'Alt+4'})
        self.assertEqual([key for key, words in WINDOW.items() if words not in source], [])
        pressed = source.split('    case IM_KEY_DOWN:\n')[1].split('    case IM_TEXT_INPUT:\n')[0]
        self.assertEqual({*re.findall(r"e->key [=!<>]= ('.'|\d+)", pressed)},  # a new one belongs in the guide
                         {*"'1' '4' 'C' 'H' 'V' 8 9 13 27 32 35 36 37 38 39 40 256".split()})

    def test_an_example_that_nobody_presses_is_refused(self):
        text = read('docs/guide/standard.md')
        self.assertEqual(len(FIXTURE.examples(text)), text.count('\n| `'))
        for right, wrong in (('| `9` `√x` | 3 |', '| 9 `√x` | 3 |'), ('| `9` `√x` | 3 |', '| `9` `√x` |'),
                             ('After an error', 'So 1 ÷ 3 × 3 is 1. After an error'),
                             ('| You press | It shows |', '| You type | You see |')):
            self.assertIn(right, text)
            with self.subTest(wrong), self.assertRaises(ValueError):
                FIXTURE.examples(text.replace(right, wrong))
        with self.assertRaisesRegex(ValueError, 'no such key: F99'):
            FIXTURE.bindings(read('docs/guide/keys.md').replace('| F9 |', '| F99 |'))
        with tempfile.TemporaryDirectory() as empty, self.assertRaisesRegex(ValueError, 'standard.md: cannot be read'):
            FIXTURE.main(empty, Path(empty) / 'out.h')

    def test_every_guide_can_be_reached(self):
        self.assertEqual(sorted(GUIDE), sorted(f'docs/guide/{path.name}' for path in (ROOT / 'docs/guide').iterdir()))
        self.assertEqual([page for page in GUIDE if f']({page})' not in read('README.md')], [])

    def test_the_guide_calls_nothing_unfinished_that_is_done(self):
        plan = read('todo/01-calculator/TODO-02-windows-11-design.md')
        for page, count in (('files', 1), ('accessibility', 3)):
            text = read(f'docs/guide/{page}.md')
            self.assertEqual(len(re.findall(r'\[section \d+', text)), count)
            self.assertEqual(unfinished(text, plan), [])
        missing = text.split('## What is missing?')[1].strip().splitlines()
        self.assertEqual([line for line in missing if '[section ' not in line], [])
        done = re.sub(r'(\| §23 \|.*\|) \[ \] \|', r'\1 [x] |', plan)
        self.assertEqual(unfinished(text, done), ['23, Screen reader'])
        self.assertEqual(unfinished(text.replace('23, Screen', '24, Screen'), plan), ['24, Screen reader'])

    def test_the_program_writes_no_file_as_the_guide_says(self):
        def writes(source):
            calls = r'im_(?:write|publish|file|move|delete|make|app_data|settings)\w*|store_file_\w+|Reg\w+'
            return re.findall(rf'\b(?:{calls})\(', source)
        self.assertIn('Calculator writes no file and no setting today', read('docs/guide/files.md'))
        program = re.search(r'set\(STANDARD ([^"]+)', read('CMakeLists.txt'))[1].split()
        self.assertIn('src/store_file.c', program)  # built and tested, and called by nothing yet
        for name in ['src/main.c', *program]:
            if name != 'src/store_file.c':
                self.assertEqual(writes(read(name)), [], name)
        self.assertEqual(writes('store_file_open(&file); im_write('), ['store_file_open(', 'im_write('])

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
