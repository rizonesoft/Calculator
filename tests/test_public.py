"""Hold what the public pages say to the files behind them."""
import hashlib
from pathlib import Path
import posixpath
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
PAGES = ['README.md', 'docs/building.md', 'docs/performance.md']
SECTIONS = {'Standard': 11, 'History': 15, 'Scientific': 16, 'Programmer': 17, 'Converter': 18, 'Date calculation': 19,
            'Settings': 20, 'Keep on top': 21}  # of the plan that builds the pages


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


def misses(text):
    """What a person needs to build the program and the page does not say."""
    needs = {'command': '\n```\npython ../SDK/tools/app_build.py .\n```\n', 'guide': '](docs/building.md)',
             'Python': 'Python 3.12', 'Pillow': 'Pillow', 'SDK': 'in a folder named `SDK` beside this one'}
    return [name for name, words in needs.items() if words not in text.replace('\r\n', '\n')]


def wrong_banner(text):
    sources = {theme: f'(prefers-color-scheme: {theme})" srcset="brand/banner-{theme}.png"'
               for theme in ('dark', 'light')}
    sources['fallback'] = '" src="brand/banner-light.png" width="100%">'
    return [name for name, words in sources.items() if words not in text]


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

    def test_the_banner_follows_the_theme(self):
        text = read('README.md')
        self.assertEqual(wrong_banner(text), [])
        for name, right, wrong in (('dark', 'srcset="brand/banner-dark', 'srcset="brand/banner-light'),
                                   ('fallback', ' src="brand/banner-light', ' src="brand/banner-dark')):
            self.assertEqual(wrong_banner(text.replace(right, wrong)), [name])
        self.assertGreater(len(re.search(r'<img alt="([^"]+)"', text).group(1)), 60)

    def test_the_build_badge_follows_a_workflow_on_main(self):
        name = re.search(r'actions/workflows/([\w-]+\.yml)/badge\.svg\?branch=main', read('README.md')).group(1)
        workflow = read(f'.github/workflows/{name}')
        self.assertRegex(workflow, r'push:\n\s+branches: \[main\]')
        self.assertIn('app_build.py', workflow)

    def test_every_page_has_the_state_of_its_section(self):
        text, plan = read('README.md'), read('todo/01-calculator/TODO-02-windows-11-design.md')
        self.assertEqual(wrong_pages(text, plan), [])
        self.assertEqual(wrong_pages(text.replace('| Settings | 📋', '| Settings | ✅'), plan), ['Settings'])
        self.assertEqual(wrong_pages(text.replace('| History |', '| Past |'), plan), ['History', 'Past'])
        later = re.sub(r'(\| 16 \| §16 \|.*\|) \[ \] \|', r'\1 [x] |', plan)
        self.assertEqual(wrong_pages(text, later), ['Scientific'])  # The page falls behind when a section is done.
        shown = re.findall(r'_PAGE\] = \{"[^"]+", "([^"]+)"', read('src/window.c'))
        self.assertLessEqual({*shown}, SECTIONS.keys())
        self.assertIn('no release yet', text)

    def test_a_person_can_build_it(self):
        text = read('README.md')
        self.assertEqual(misses(text), [])
        self.assertEqual(misses(text.replace('app_build.py .', 'app_bild.py .')), ['command'])
        self.assertEqual(misses(text.replace('docs/building.md', 'docs/performance.md')), ['guide'])
        sdk = ROOT.parent / 'SDK/tools'
        self.assertTrue((sdk / 'app_build.py').is_file() or not sdk.is_dir())

    def test_the_pictures_are_those_of_brand(self):
        text = read('identity/README.md')
        commit = re.search(r'Impossible Brand at commit ([0-9a-f]{40})', text).group(1)
        sums = dict(re.findall(r'^\| `brand/([\w-]+\.png)` \| `([0-9a-f]{64})` \|', text, re.M))
        self.assertEqual(sums.keys(), {path.name for path in (ROOT / 'brand').iterdir()})
        for name, digest in sums.items():
            picture = (ROOT / 'brand' / name).read_bytes()
            self.assertEqual(hashlib.sha256(picture).hexdigest(), digest, name)
            found = subprocess.run(['git', '-C', str(ROOT.parent / 'Brand'), 'show',
                                    f'{commit}:identity/programs/calculator/{name}'], capture_output=True, timeout=30)
            if found.returncode == 0:  # Only where Brand is beside this folder.
                self.assertEqual(found.stdout, picture, name)


if __name__ == '__main__':
    unittest.main()
