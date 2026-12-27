"""Hold what the public pages say to the files behind them.

The SDK's tools/program_pages.py holds the parts that it writes itself.
"""
import contextlib
import hashlib
from html.parser import HTMLParser
import importlib
import io
import os
from pathlib import Path
import posixpath
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).parent))
import guide_fixture as FIXTURE

ROOT = Path(__file__).resolve().parents[1]
GUIDE = [f'docs/guide/{name}.md' for name in ('standard', 'keys', 'files', 'accessibility')]
PAGES = ['README.md', 'docs/building.md', 'docs/performance.md', *GUIDE]
PAGE_KEY = "if (e->mods == IM_MOD_ALT) {\n            if (e->key >= '1' && e->key <= '4') {\n" \
    "                Page page = (Page)(e->key - '1');\n                if (a->page == SMALL_PAGE) {\n" \
    "                    calculator_leave_small(window, page);\n                    return true;\n" \
    "                }\n                return calculator_switch(window, page);"
CLIPBOARD = "if (e->mods == IM_MOD_CTRL && (e->key == 'C' || e->key == 'V')) {\n            " \
    "calculator_clipboard(window, e->key == 'V')"
WINDOW = {  # keys of docs/guide/keys.md, what they do, and the words of src/ that make them do it
    'Alt+1': ('Opens Standard', PAGE_KEY), 'Alt+2': ('Opens Scientific', PAGE_KEY),
    'Alt+3': ('Opens Programmer', PAGE_KEY), 'Alt+4': ('Opens Date calculation', PAGE_KEY),
    'Tab, Shift+Tab': ('Goes to the next button, or back',
                       'if (e->key == 9 && !(e->mods & ~IM_MOD_SHIFT)) return traverse(a, e->mods != 0, false)'),
    'Arrow keys': ('Go from button to button once one is chosen',
                   'if (a->focus >= 0 && a->focus < RESULT && !e->mods && e->key >= 37 && e->key <= 40)\n'
                   '            return move_key(a, e->key)'),
    'Enter, Space': ('Press the chosen button',
                     'if (!e->mods && (e->key == 13 || e->key == 32) && a->focus != NO_CONTROL &&\n'
                     '            !(a->page == SCIENTIFIC_PAGE && a->focus == RESULT && !a->sci.finished && e->key == 13)) {\n'
                     '            activate(window, a->focus)'),
    'Ctrl+C': ('Copies the result', CLIPBOARD), 'Ctrl+V': ('Pastes a number', CLIPBOARD),
    'Left, Right': ('Move a number that is too long for the display',
                    '!e->mods && a->overflow &&\n            (a->focus == NO_CONTROL || a->focus == RESULT) && '
                    '(e->key == 37 || e->key == 39)) {'),
    'Home, End': ('Show the start or the end of such a number',
                  '!e->mods && (e->key == 36 || e->key == 35)) {\n            '
                  'a->scroll = e->key == 36 ? a->overflow : 0'),
    'Esc': ('Lets go of a held button, or cancels a pending clipboard retry without clearing the operand',
            'if (e->key == 27 && a->down != NO_CONTROL) {\n            a->blocked[27] = true;\n            cancel(a);'),
    'Menu key, Shift+F10': ('Opens the menu of the result once it is chosen; Esc closes it',
                            'im_menu_context_key(&input);\n    if (key && a->focus != RESULT) return false'),
    'Esc in the small window': ('Clears a sum as `C` does, and goes back to the full window once nothing is there',
                                'if (e->key == 27 && !e->mods && a->page == SMALL_PAGE && blank(&a->calc)) {\n            '
                                'activate(window, PAGE_ACTION)'),
    'Alt+H': ('Opens or closes the history and memory pane',
              "if (e->key != 'H' || !calculator_enabled(a, HISTORY)) return false"),
    'Ctrl+Z': ("Undoes in Scientific's unified history (or empty-stack pane fallback), the pane, or Programmer narrowing",
               "e->key == 'Z'"),
    'Ctrl+Y, Ctrl+Shift+Z': ("Redoes in Scientific's unified history (expression edits and Memory M+ or M- updates)",
                             "e->key == 'Y'"),
    'Ctrl+Shift+Left, Ctrl+Shift+Right, Ctrl+Shift+Home, Ctrl+Shift+End': (
        'Scrolls a clipped Scientific live preview without moving the expression caret',
        'scientific_preview_nav_key(a, e)')}
HEADS = {'docs/guide/standard.md': [('You press', 'It shows')],
         'docs/guide/keys.md': [('Keyboard', 'Button'), ('Keyboard', 'What it does')],
         'docs/guide/files.md': [], 'docs/guide/accessibility.md': []}
READ = {'docs/guide/standard.md': '4da07a56591b955d', 'docs/guide/keys.md': '7d18e343d95a0923',
        'docs/guide/files.md': '41b510a1596b80c3', 'docs/guide/accessibility.md': 'a56da86ac5427690'}
TAKES = {'dispatch': 'eedb48f3a61e4606', 'calculator_event': 'e7dc4de13fec8b28',
         'handle_pane_key': 'd30773ceaf7a6ecc', 'side_pane_event': 'e75b0b1bc8dc3542',
         'page_input': 'aca3a6d2158222f5', 'result_menu_input': '759e1d8c5cbfe834',
         'scientific_key': '28ba6d1f3a3a74a6', 'scientific_nav_key': '1307d2b29ee6a9ee',
         'scientific_preview_nav_key': '729ec9aeb2cf357a',
         'scientific_tooltip_on_event': 'd3083afd705c5d4c',
         'programmer_key': 'ccca22be73028623', 'programmer_nav_key': 'b450d46131e00d47',
         'programmer_menu_input': 'bc828e6908058881'}
# All that build.yml asks GitHub for.
ASKED = {'${{ steps.sdk.outputs.commit }}', "${{ hashFiles('SDK/toolchain.json') }}",
         "${{ github.event_name == 'pull_request' && github.ref || github.run_id }}"}
LIST = """
## How do I use it?

- [Standard](docs/guide/standard.md): sums, percent, repeating, memory and copying.
- [Keys](docs/guide/keys.md): every key of the keyboard that does something.
- [Accessibility](docs/guide/accessibility.md): keyboard, contrast, large text, and what is missing.
- [Files and settings](docs/guide/files.md): what Calculator writes, and how to remove it.

"""  # of README.md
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
# What each workflow says, as it was last read: test_every_workflow_was_read_as_it_is.
WORKFLOWS = {'build.yml': 'a9b7ffbad45f719a',
             'native-input.yml': '92622c7198c0f601',
             'site.yml': 'cdc87a4af2e6d963'}


def read(name):
    return (ROOT / name).read_text(encoding='utf-8')


def git(folder, *command):
    return subprocess.run(['git', '-C', folder, *command], capture_output=True, timeout=30)


def links(text):
    """Where a page leads: Markdown with or without a title, references, and HTML in either quotes. Code and comments
    are shown or left out as they are, so nothing in them leads anywhere."""
    text = re.sub(r'<!--.*?-->|^(```|~~~).*?^\1|(`+)(?!`).*?(?<!`)\2(?!`)', '', text, flags=re.M | re.S)
    found = re.findall(r'\]\(\s*<?([^)\s>]+)', text) + re.findall(r'^ {0,3}\[[^\]]+\]: *<?([^\s>]+)', text, re.M)
    found += re.findall(r'<([a-z][a-z0-9+.-]*:[^\s>]+)>', text, re.I)
    for name, _, value in re.findall(r'\b(src|srcset|href)\s*=\s*(["\'])(.*?)\2', text, re.I | re.S):
        found += [part.split()[0] for part in value.split(',')] if name.lower() == 'srcset' else [value.strip()]
    return found


def summed(text):
    return hashlib.sha256(text.encode()).hexdigest()[:16]


def said(workflow):
    """What a workflow tells GitHub: without the empty lines and those of comment."""
    return '\n'.join(line.rstrip() for line in workflow.split('\n') if not re.match(r' *(#|$)', line))


def broken(text, folder, files):
    """The links to files that Git does not keep in this project under exactly that name, as GitHub looks for them."""
    local = [link for link in links(text) if not re.match(r'https?:|#', link)]
    return [link for link in local if posixpath.normpath(posixpath.join(folder, link.split('#')[0])) not in files]


def opened(everything=False):
    """The pages that a person can open today, by the keys and the button of src/standard.c, or all that the window has a size for."""
    pages = re.findall(r'\[(\w+_PAGE)\] = \{"([^"]+)", (?:"([^"]+)"|NULL)', read('src/window.c'))
    assert len(pages) == read('src/window.c').count('_PAGE] = {')
    source = read('src/standard.c')
    keys = re.findall(r"if \(e->key >= '1' && e->key <= '(\d)'\) \{\n +Page page = \(Page\)\(e->key - '1'\);\n(?:[^{}]*\{[^{}]*\})?"
                      r"\n +return calculator_switch\(window, page\);", source)
    small = source.count('calculator_small(window, app->page == STANDARD_PAGE)')
    assert (len(keys), small) == (1, 1), 'the pages open in another way now: say here how'
    first = re.findall(r'\b\w+_PAGE\b', read('src/window.h'))[:len(pages) if everything else int(keys[0])] + ['SMALL_PAGE']
    return {title or name.replace('-', ' ').capitalize() for page, name, title in pages if page in first}


def wrong_pages(text, plan):
    """The pages without a row or a section, and those whose state is not that of their section in the plan and that of
    the window: done, a page that opens and is not done, or none."""
    rows = dict(re.findall(r'^\| ([A-Z][\w ]+) \| (\S+) \|', text, re.M))
    names = re.findall(r'^\| ([A-Z][\w ]+) \| \S+ \|', text, re.M)
    done = {int(n) for n in re.findall(r'^\| \d+ \| §(\d+) \|.*\| \[x\] \|', plan, re.M)}
    words = dict(re.findall(r'^\| ([A-Z][\w ]+) \| \S+ \| (.+) \|$', text, re.M))
    return sorted(page for page in rows.keys() | SECTIONS.keys()
                  if names.count(page) != 1 or page not in SECTIONS
                  or rows[page] != ('✅' if SECTIONS[page] in done else '🚧' if page in opened() else '📋')
                  or bool(re.search(r'(?i)\bnot\b.* yet\b', words[page])) != (SECTIONS[page] not in done)
                  or rows[page] == '🚧' and not words[page].startswith('Opens')
                  or rows[page] == '📋' and not words[page].startswith('Not in the window yet.'))


def unfinished(text, plan):
    """The sections that a guide calls unfinished and that are done, have another name or are not there."""
    wrong = []
    for number, title in re.findall(r'\[section (\d+), ([^\]]+)\]\([^)]*TODO-02[^)]*\)', text):
        if not re.search(rf'^\| \d+ \| §{number} \| {re.escape(title)} \|.*\| \[ \] \|$', plan, re.M):
            wrong.append(f'{number}, {title}')
    return wrong


def require_repair_tool(sdk_tools, env=None):
    """Return program_repair.py when present, fail in hosted CI when missing, or return None locally."""
    tool = Path(sdk_tools) / 'program_repair.py'
    if tool.is_file():
        return tool
    if (os.environ if env is None else env).get('GITHUB_ACTIONS') == 'true':
        raise AssertionError(
            f'hosted CI must check out SDK beside Calculator before tests.test_public: missing {tool}')
    return None


def hosted_build_proof_errors(candidate_sha, runs):
    """Return errors when no run proves build.yml succeeded on the exact main push commit."""
    if not isinstance(candidate_sha, str) or not re.fullmatch(r'[0-9a-f]{40}', candidate_sha):
        return ['candidate commit is not a full hash']
    required = ('build and test', 'engine with sanitizers')
    matching = [run for run in runs if run.get('headSha') == candidate_sha
                and run.get('event') == 'push' and run.get('headBranch') == 'main']
    if not matching:
        return [f'no push run on main for {candidate_sha}']
    reasons = []
    for run in matching:
        run_id = run.get('databaseId', 'unknown')
        if run.get('status') != 'completed' or run.get('conclusion') != 'success':
            reasons.append(f"run {run_id} is {run.get('status')}/{run.get('conclusion')}")
            continue
        jobs = {job.get('name'): job.get('conclusion') for job in run.get('jobs') or []}
        missing = [name for name in required if name not in jobs]
        failed = [f"{name}={jobs[name]}" for name in required if name in jobs and jobs[name] != 'success']
        if not missing and not failed:
            return []
        if missing:
            reasons.append(f"run {run_id} missing jobs: {', '.join(missing)}")
        if failed:
            reasons.append(f"run {run_id} jobs not successful: {', '.join(failed)}")
    return reasons


class Tags(HTMLParser):
    """The elements of a text that no closing tag has ended."""
    def __init__(self):
        super().__init__()
        self.open = []

    def handle_starttag(self, tag, attrs):
        if tag not in ('img', 'br', 'hr', 'source'):
            self.open.append(tag)

    def handle_endtag(self, tag):
        if tag in self.open:
            del self.open[len(self.open) - 1 - self.open[::-1].index(tag):]


class Public(unittest.TestCase):
    def test_every_link_is_a_file_that_git_keeps(self):
        listed = subprocess.run(['git', '-C', str(ROOT), 'ls-files'],
                                capture_output=True, text=True, encoding='utf-8', timeout=30, check=True)
        files = {name for name in listed.stdout.splitlines() if (ROOT / name).exists()}  # git add a new page first
        for page in PAGES:
            with self.subTest(page):
                self.assertEqual(broken(read(page), posixpath.dirname(page), files), [])
                self.assertEqual(broken(read(page).replace('\n', '\r\n'), posixpath.dirname(page), files), [])
        bad = ('[](docs/none.md) [](../SDK/README.md) [](Docs/building.md) [](docs/building.md#x) '
               '<img src="none.png">\n[one]: ../../outside.md\n[](docs/title.md "title") <a href=\'../quote.md\'>')
        self.assertEqual({*broken(bad, '', files)}, {'docs/none.md', '../SDK/README.md', 'Docs/building.md', 'none.png',
                                                  '../../outside.md', 'docs/title.md', '../quote.md'})

    def test_the_website_has_its_address(self):
        self.assertEqual(json.loads(read('app.json'))['page']['address'], 'https://calculator.impossibleos.co/')

    def test_every_page_of_the_guide_was_read(self):
        """No program can tell whether a sentence holds a sum or a link out of the project. So a person reads every
        change of a page, tables included, and writes down the sum of what was read. The tables are pressed as well."""
        def sums(change=lambda text: text):
            texts = {page: change(read(page)) for page in GUIDE}
            self.assertEqual({page: [*FIXTURE.tables(text)[0]] for page, text in texts.items()}, HEADS)
            return {page: summed(text) for page, text in texts.items()}
        self.assertEqual(sums(), READ, 'Read the changed page: no sum outside a table, no link out of the project. '
                                       'Then its new sum goes into READ.')
        row = '| Ctrl+C | Copies the result |'
        for words in ('2 * 3 = 7.', '⅓ + ⅓ = ⅓.', 'One plus two equals four.', 'See www.example.org',
                      '[out]:\n  ../../../outside.md\n\n[out]', '<a href=//example.org>x</a>'):
            with self.subTest(words):
                self.assertFalse(sums(lambda text: f'{text}\n{words}\n').items() & READ.items())
        self.assertIn(row, read('docs/guide/keys.md'))
        linked = f'| Ctrl+C | [Copies the result](https://example.org) |\n{row}'
        changed = sums(lambda text: text.replace(row, linked))
        self.assertEqual({page for page in GUIDE if changed[page] != READ[page]}, {'docs/guide/keys.md'})
        with self.assertRaisesRegex(ValueError, 'two rows'):
            FIXTURE.window_keys(read('docs/guide/keys.md').replace(row, linked))
        with self.assertRaises(AssertionError):
            sums(lambda text: f'{text}\n| 2 * 3 | 7 |\n')

    def test_the_build_badge_follows_a_workflow_on_main(self):
        name = re.search(r'actions/workflows/([\w-]+\.yml)/badge\.svg\?branch=main', read('README.md')).group(1)
        workflow = read(f'.github/workflows/{name}')
        self.assertIn('\non:\n  push:\n  pull_request:\n', workflow)  # each branch, not main alone
        self.assertIn('run: python SDK/tools/app_build.py Calculator', workflow)
        # Every step runs on every push.
        self.assertNotRegex(workflow, r'\n[ -]+(if|continue-on-error|branches|paths)[\w-]*:')
        self.assertIn(f'`.github/workflows/{name}`', read('docs/building.md'))

    def test_every_page_that_works_has_a_picture(self):
        def missing(text, page):
            works = re.findall(r'^\| ([^|]+) \| ✅ \|', text, re.M)
            self.assertTrue(works)
            named = [shot['name'] for shot in page['screenshots']]
            return [name for name in works if name.lower().replace(' ', '-') not in named]
        text, page = read('README.md'), json.loads(read('app.json'))['page']
        self.assertEqual(missing(text, page), [])
        self.assertEqual(missing(text.replace('| Date calculation | 🚧 |', '| Date calculation | ✅ |'), page), ['Date calculation'])
        shots = page['screenshots']
        self.assertEqual(missing(text, {'screenshots': []}), [name for name in ('Standard', 'Scientific', 'Programmer', 'History', 'Keep on top')
                                                              if f'| {name} | ✅ |' in text])
        works = text.replace('| Keep on top | 🚧 |', '| Keep on top | ✅ |')
        self.assertEqual(missing(works, page), [])
        without = [shot for shot in shots if shot['name'] != 'keep-on-top']
        self.assertEqual(missing(works, {'screenshots': without}), ['Keep on top'])

    def test_every_workflow_was_read_as_it_is(self):
        """A look for single words is got round by a second space, a line further down or a step that is switched off. So
        each workflow is held whole. Before a sum is changed here, read that workflow again: what starts it, what each job
        may write, that a pull request gets no right and no secret, that no step is left out, and that only a commit that
        passed is published. The two tests below name the bounds one by one."""
        folder = ROOT / '.github/workflows'
        kit_owned = {'pre-commit-commits.yml', 'kit-tests.yml'}  # Conclave-SDK kits write these two
        ours = {path.name for path in folder.iterdir()} - kit_owned
        self.assertEqual({name: summed(said(read(f'.github/workflows/{name}'))) for name in ours}, WORKFLOWS)
        extra = ours | {'unreviewed.yml'}
        self.assertNotEqual(extra, set(WORKFLOWS))
        site = read('.github/workflows/site.yml')
        for right, wrong in (('  workflow_dispatch:\n', '  workflow_dispatch:\n\n  pull_request:\n'),
                             ('minutes: 20\n', 'minutes: 20\n    permissions:\n      contents:  write\n'),
                             ('      - name: What the pages say is so\n', '      - name: What the pages say is so\n        if: false\n')):
            self.assertEqual(site.count(right), 1)
            self.assertNotEqual(summed(said(site.replace(right, wrong))), WORKFLOWS['site.yml'])
        self.assertEqual(summed(said(site.replace('\njobs:', '\n\n# A comment is no change.\njobs:'))), WORKFLOWS['site.yml'])

    def test_the_build_on_github_keeps_its_bounds(self):
        def loose(text):
            sdk = re.findall(r'repository: rizonesoft/ImpossibleSDK\n\s+ref: (.*)', text)
            jobs = re.split(r'\n  (?=[\w-]+:\n)', text.split('\njobs:\n')[1])
            machines = [re.findall(r'\n    runs-on: (windows|ubuntu)-latest\n', job) for job in jobs]
            wrong = {'writes': len(re.findall(r'\bwrite\b|write-all', text)) > 0,
                     'a secret': 'secret' in text.lower() or {*re.findall(r'\$\{\{.*?\}\}', text, re.S)} != ASKED,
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
                                   ('fetch-depth: 0', "token: ${{ secrets['KEY'] }}", 'a secret'),
                                   ('fetch-depth: 0', 'token: ${{ toJSON(Secrets) }}', 'a secret'),
                                   ('fetch-depth: 0', 'token: ${{ github.token }}', 'a secret'),
                                   ('\n  sanitizers:', '\n  own:\n    secrets: inherit\n  sanitizers:', 'a secret'),
                                   ('pull_request:', 'pull_request_target:', 'pull_request_target'),
                                   ('ubuntu-latest', 'self-hosted', 'machine'),
                                   ('\n  sanitizers:', '\n  own:\n    runs-on:\n      - own\n  sanitizers:', 'machine'),
                                   ('  push:\n', '  push:\n    branches: [main]\n', 'branches'),
                                   ('echo "commit=$commit"', f'echo "commit={"0" * 40}"', 'another SDK'),
                                   ('commit = json.load', 'commit = "0" * 40 or json.load', 'another SDK'),
                                   ('ref: ${{ steps.sdk.outputs.commit }}', 'ref: main', 'another SDK')):
            self.assertIn(name, loose(text.replace(right, wrong)))

    def test_hosted_build_proof_matches_exact_main_push_commit(self):
        sha = 'a' * 40
        older = 'b' * 40
        good_jobs = [{'name': 'build and test', 'conclusion': 'success'},
                     {'name': 'engine with sanitizers', 'conclusion': 'success'}]
        good_run = {'databaseId': 123, 'headSha': sha, 'headBranch': 'main', 'event': 'push',
                    'status': 'completed', 'conclusion': 'success', 'jobs': good_jobs}
        self.assertEqual(hosted_build_proof_errors(sha, [good_run]), [])
        self.assertEqual(hosted_build_proof_errors(sha, [{**good_run, 'headSha': older}, good_run]), [])
        for bad_sha in ('', 'abc123', 'A' * 40, None):
            with self.subTest(bad_sha=bad_sha):
                self.assertEqual(hosted_build_proof_errors(bad_sha, [good_run]),
                                 ['candidate commit is not a full hash'])
        bad_runs = [
            ('earlier sha', {**good_run, 'headSha': older}),
            ('other branch', {**good_run, 'headBranch': 'waiting/check'}),
            ('pull_request event', {**good_run, 'event': 'pull_request'}),
            ('workflow_dispatch event', {**good_run, 'event': 'workflow_dispatch'}),
            ('in_progress status', {**good_run, 'status': 'in_progress', 'conclusion': None}),
            ('failure conclusion', {**good_run, 'conclusion': 'failure'}),
            ('missing sanitizers job', {**good_run, 'jobs': [good_jobs[0]]}),
            ('missing build job', {**good_run, 'jobs': [good_jobs[1]]}),
            ('failed job', {**good_run, 'jobs': [good_jobs[0], {**good_jobs[1], 'conclusion': 'failure'}]}),
            ('cancelled job', {**good_run, 'jobs': [{**good_jobs[0], 'conclusion': 'cancelled'}, good_jobs[1]]}),
            ('skipped job', {**good_run, 'jobs': [good_jobs[0], {**good_jobs[1], 'conclusion': 'skipped'}]}),
            ('in_progress job', {**good_run, 'jobs': [good_jobs[0], {**good_jobs[1], 'conclusion': None}]}),
        ]
        for label, bad_run in bad_runs:
            with self.subTest(label=label):
                self.assertTrue(hosted_build_proof_errors(sha, [bad_run]))

    def test_the_daily_run_keeps_its_bounds(self):
        def loose(text):
            """What the pages' workflow may not do, or does not do any more."""
            head, jobs = text.split('\njobs:\n')
            job = {part.split(':')[0].strip(): part for part in re.split(r'\n(?=  [\w-]+:\n)', '\n' + jobs)[1:]}
            rights = {name: re.findall(r'(\S+): write', part) for name, part in job.items()}
            wrong = {
                'starts': '\non:\n  schedule:\n    - cron: "17 3 * * *"\n  push:\n    branches: [main]\n'
                          '  workflow_dispatch:\n\n' not in head,
                'rights': '\npermissions:\n  contents: read\n' not in head or rights != {
                    'repair': ['contents', 'issues'], 'look': [], 'site': ['pages', 'id-token']},
                'a repair on a push': "\n    if: github.event_name != 'push'\n" not in job.get('repair', ''),
                'a site that did not pass':
                    '\n    needs: look\n    if: "!cancelled() && needs.look.result == \'success\'"\n'
                    not in job.get('site', ''),
                'another commit': '\n    with:\n      commit: ${{ needs.look.outputs.commit }}\n' not in job.get('site', ''),
                'a look that is left out': any(words not in job.get('look', '') for words in (
                    '\n    needs: repair\n    if: "!cancelled()"', 'run: python -m unittest tests.test_public\n',
                    'run: Calculator/tools/sanitize.sh SDK\n', 'python Calculator/tests/site_check.py _site'))
                    or 'continue-on-error' in text,
                'sdk checkout before public tests': not (
                    'path: SDK\n' in job.get('look', '')
                    and 'run: python -m unittest tests.test_public\n' in job.get('look', '')
                    and job['look'].index('path: SDK\n') < job['look'].index(
                        'run: python -m unittest tests.test_public\n')),
                'a secret': 'secrets' in text}
            return [name for name, found in wrong.items() if found]
        text = read('.github/workflows/site.yml')
        self.assertEqual(loose(text), [])
        for right, wrong, name in (('  schedule:\n    - cron: "17 3 * * *"\n', '', 'starts'),
                                   ('  workflow_dispatch:\n', '  workflow_dispatch:\n  pull_request:\n', 'starts'),
                                   ('contents: read\n\n', 'contents: write\n\n', 'rights'),
                                   ('      issues: write\n', '      issues: write\n      actions: write\n', 'rights'),
                                   ("github.event_name != 'push'", 'always()', 'a repair on a push'),
                                   (" && needs.look.result == 'success'", '', 'a site that did not pass'),
                                   ('    with:\n      commit: ${{ needs.look.outputs.commit }}\n', '', 'another commit'),
                                   ('run: Calculator/tools/sanitize.sh SDK', 'run: true', 'a look that is left out')):
            self.assertIn(right, text)
            with self.subTest(wrong):
                self.assertEqual(loose(text.replace(right, wrong)), [name])
        public_step = (
            '      - name: What the pages say is so\n'
            '        working-directory: Calculator\n'
            '        run: python -m unittest tests.test_public\n')
        sdk_step = '      - name: The commit of Impossible SDK\n'
        self.assertIn(public_step, text)
        self.assertIn(sdk_step, text)
        reordered = text.replace(public_step, '', 1).replace(sdk_step, public_step + sdk_step, 1)
        self.assertEqual(loose(reordered), ['sdk checkout before public tests'])

    def test_every_page_has_the_state_of_its_section(self):
        text, plan = read('README.md'), read('todo/01-calculator/TODO-02-windows-11-design.md')
        self.assertEqual(wrong_pages(text, plan), [])
        self.assertEqual(wrong_pages(text.replace('| Settings | 📋', '| Settings | ✅'), plan), ['Settings'])
        self.assertEqual(wrong_pages(text.replace('| History |', '| Past |'), plan), ['History', 'Past'])
        twice = text.replace('| Scientific |', '| Scientific | 📋 | Not in the window yet. |\n| Scientific |')
        self.assertEqual(wrong_pages(twice, plan), ['Scientific'])
        later = re.sub(r'(\| 19 \| §19 \|.*\|) \[ \] \|', r'\1 [x] |', plan)
        self.assertEqual(wrong_pages(text, later), ['Date calculation'])  # The page falls behind when a section is done.
        boast = text.replace('Opens with its heading only. Its fields are not there yet; the arithmetic is done and tested.', 'Fully working.')
        self.assertEqual(wrong_pages(boast, plan), ['Date calculation'])
        for right, wrong in (('| Date calculation | 🚧', '| Date calculation | 📋'), ('| Date calculation | 🚧', '| Date calculation | ❓'),
                             ('Opens with its heading only. Its', 'Not in the window yet. Its')):
            self.assertEqual(wrong_pages(text.replace(right, wrong), plan), ['Date calculation'])
        self.assertEqual(wrong_pages(text.replace('| Settings | 📋', '| Settings | 🚧'), plan), ['Settings'])
        for page in opened() - {'Standard'}:  # A page that opens is never said to be missing.
            gone = re.sub(rf'(\| {page} \|) [🚧✅] \| .+ \|', r'\1 📋 | Not in the window yet. |', text)
            self.assertNotEqual(gone, text)
            self.assertEqual(wrong_pages(gone, plan), [page])
        self.assertEqual(opened(), {'Standard', 'Scientific', 'Programmer', 'Date calculation', 'Keep on top'})
        self.assertLessEqual(opened(everything=True), SECTIONS.keys())

    def test_the_guide_names_every_key(self):
        """tests/engine_tests.c presses every key there is for the buttons and tests/standard_tests.c for the window.
        Here is what the page says that each one does."""
        text, source = read('docs/guide/keys.md'), read('src/standard.c') + read('src/clipboard.c')
        named = {key: does for key, does in FIXTURE.tables(text)[0]['Keyboard', 'What it does']}
        self.assertEqual(named, {key: does for key, (does, _) in WINDOW.items()})
        self.assertEqual([key for key, (_, words) in WINDOW.items() if words not in source], [])

    def test_the_keys_page_was_read_with_the_code_that_takes_the_keys(self):
        """guide_window_keys presses the keys in many states and not in every one. So a person reads docs/guide/keys.md
        again with every change of a function that looks at a key, and writes down the sum of what was read."""
        looks = re.compile(r'(?:->|\.)(?:key|codepoint|mods)\b|\bIM_KEY|\bIM_TEXT_INPUT')

        def takes(change=lambda text: text):
            """The sum of each function that looks at a key, and how often a line outside a function does."""
            found, outside = {}, 0
            for path in sorted((ROOT / 'src').glob('*.[ch]')):
                if path.name != 'capture.c':  # the pictures for the pages; it is not in Calculator.exe
                    text = change(path.read_text(encoding='utf-8'))
                    parts = re.split(r'(^[a-z][^\n;=]*\([^;]*?\) \{\n.*?^\}\n)', text, flags=re.M | re.S)
                    outside += sum(len(looks.findall(part)) for part in parts[::2])
                    found |= {part.partition('(')[0].split()[-1].strip('*'): summed(part)
                              for part in parts[1::2] if looks.search(part)}
            return found, outside
        self.assertEqual(takes(), (TAKES, 0), 'Read docs/guide/keys.md with what changed, and press the new key in '
                                              'tests/standard_tests.c. Then the new sum goes into TAKES.')
        key = "if (e->key == 27 && a->down != NO_CONTROL) {"
        self.assertIn(key, read('src/standard.c'))
        self.assertNotEqual(takes(lambda text: text.replace(key, key.replace('27', '27 || e->key == 46')))[0], TAKES)
        more = 'bool more(const im_event *e) {\n    return e->key == 7;\n}\n'
        self.assertIn('more', takes(lambda text: text + more)[0])

    def test_an_example_that_nobody_presses_is_refused(self):
        text = read('docs/guide/standard.md')
        self.assertEqual(len(FIXTURE.examples(text)), text.count('\n| `'))
        for right, wrong in (('| `9` `√x` | 3 |', '| 9 `√x` | 3 |'), ('| `9` `√x` | 3 |', '| `9` `√x` |'),
                             ('| You press | It shows |', '| You type | You see |')):
            self.assertIn(right, text)
            with self.subTest(wrong), self.assertRaises(ValueError):
                FIXTURE.examples(text.replace(right, wrong))
        keys = read('docs/guide/keys.md')
        for right, wrong, fault in (('| F9 |', '| F99 |', 'no such key: F99'),
                                    ('| F9 | `±` |', '| F9 | `CE` |\n| F9 | `±` |', 'a key with two buttons'),
                                    ('| 0 to 9 | `0` to `9` |\n', '', 'each need their row'),
                                    (' or your decimal sign', '', 'each need their row')):
            self.assertIn(right, keys)
            with self.subTest(fault), self.assertRaisesRegex(ValueError, fault):
                FIXTURE.bindings(keys.replace(right, wrong))
        with tempfile.TemporaryDirectory() as empty, self.assertRaisesRegex(ValueError, 'standard.md: cannot be read'):
            FIXTURE.main(empty, Path(empty) / 'out.h')

    def test_every_guide_can_be_reached(self):
        self.assertEqual(sorted(GUIDE), sorted(f'docs/guide/{path.name}' for path in (ROOT / 'docs/guide').iterdir()))
        def shown(text):  # code in a fence has no place before the list, so the length of a fence decides nothing
            """Whether the list of the guide stands in the page word for word, and nothing before it is still open."""
            before, _, rest = text.partition(LIST)
            words = re.sub(r'<!--.*?-->', '', before, flags=re.S)
            tags = Tags()
            tags.feed(words)
            return bool(rest) and not re.search(r'<[!?]|```|~~~', words) and tags.open == []
        text = read('README.md')
        self.assertTrue(shown(text))
        self.assertEqual([page for page in GUIDE if f']({page}): ' not in LIST], [])
        keys = '[Keys](docs/guide/keys.md)'
        for right, wrong in ((keys, f'`{keys}`'), (keys, f'\\{keys}'), (keys, f'<!-- {keys} -->'), (keys, 'Keys'),
                             (LIST, f'\n```{LIST}```\n'), (LIST, f'\n````\n```\n```{LIST}````\n'),
                             (LIST, f'\n~~~{LIST}~~~\n'), (LIST, f'\n<!--{LIST}-->\n'),
                             (LIST, f'\n<pre>{LIST}</pre>\n'), (LIST, f'\n<PRE>{LIST}</PRE>\n'),
                             (LIST, f'\n<Details>{LIST}</Details>\n'), (LIST, f'\n<?x{LIST}?>\n'),
                             (LIST, f'\n<![CDATA[{LIST}]]>\n'), (LIST, f'\n<div hidden>{LIST}</div>\n'),
                             (LIST, LIST.replace('\n- ', '\n    - '))):
            self.assertIn(right, text)
            with self.subTest(wrong):
                self.assertFalse(shown(text.replace(right, wrong)))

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
            names = r'im_(?:write|publish|file|move|delete|make|app_data|settings)\w*|store_file_\w+|Reg[A-Z]\w+'
            return re.findall(rf'\b(?:{names})\b', source)  # a call, a pointer to it or a type of it
        self.assertIn('Calculator writes no file and no setting today', read('docs/guide/files.md'))
        build = read('CMakeLists.txt')
        self.assertIn('(Calculator WINDOW TIER 2 SOURCES src/main.c ${STANDARD} ${ENGINE})', build)
        program = [name for kind in ('STANDARD', 'ENGINE')
                   for name in re.search(rf'set\({kind} ([^")]+)', build)[1].split()]
        self.assertIn('src/store_file.c', program)  # built and tested, and called by nothing yet
        for name in ['src/main.c', *program]:
            if name != 'src/store_file.c':
                self.assertEqual(writes(read(name)), [], name)
        self.assertEqual(writes('store_file_open(&file); im_write('), ['store_file_open', 'im_write'])
        self.assertEqual(writes('store_file_save (&file, state); x = &im_write;'), ['store_file_save', 'im_write'])

    def test_a_person_can_build_it(self):
        def missing(text):
            words = ('](docs/building.md)', 'Pillow and NumPy', 'before the last command',
                     '`python -m pip install -r Calculator/tools/ci-requirements.txt`', 'no release yet',
                     'no download yet', 'stand beside each other',
                     '\ngit clone https://github.com/rizonesoft/ImpossibleSDK.git SDK\n'
                     'git clone https://github.com/rizonesoft/Calculator.git Calculator\n'
                     'python SDK/tools/bootstrap.py\npython SDK/tools/app_build.py Calculator\n')
            return [word for word in words if word not in text]
        text = read('README.md')
        self.assertEqual(missing(text), [])
        self.assertTrue((ROOT / 'tools/ci-requirements.txt').is_file())
        for right, wrong in (('app_build.py Calculator', 'missing.py Calculator'), ('no release yet', 'available now'),
                             ('stand beside each other', 'are there')):
            self.assertEqual(len(missing(text.replace(right, wrong))), 1)
        pin, sdk = json.loads(read('sdk.json'))['commit'], str(ROOT.parent / 'SDK')
        if git(sdk, 'cat-file', '-e', pin).returncode == 0:  # only where the SDK is beside this folder
            for tool in ('bootstrap', 'app_build'):
                self.assertEqual(git(sdk, 'cat-file', '-e', f'{pin}:tools/{tool}.py').returncode, 0, tool)

    def test_repair_interruption_requires_sdk_in_hosted_ci(self):
        with tempfile.TemporaryDirectory() as tmp:
            missing_dir = Path(tmp) / 'missing-tools'
            with self.assertRaisesRegex(AssertionError, 'hosted CI must check out SDK'):
                require_repair_tool(missing_dir, {'GITHUB_ACTIONS': 'true'})
            self.assertIsNone(require_repair_tool(missing_dir, {}))

    def test_repair_interruption_before_and_after_push_reconciles_issues(self):
        sdk_tools = ROOT.parent / 'SDK' / 'tools'
        if require_repair_tool(sdk_tools) is None:
            self.skipTest('sibling SDK checkout is not present')
        prev_bytecode = sys.dont_write_bytecode
        prev_path = list(sys.path)
        try:
            sys.dont_write_bytecode = True
            sys.path.insert(0, str(sdk_tools))
            program_pages = importlib.import_module('program_pages')
            program_repair = importlib.import_module('program_repair')
            members = program_pages.family(ROOT.parent / 'SDK' / 'site' / 'family.json')
            with tempfile.TemporaryDirectory() as tmp:
                tmp_path = Path(tmp)
                seed, far, near = tmp_path / 'seed', tmp_path / 'far.git', tmp_path / 'near'
                seed.mkdir()
                far.mkdir()
                for rel in ('app.json', 'README.md', 'sdk.json', 'LICENSE',
                            'docs/building.md', 'docs/performance.md', 'todo/implementation-plan.md',
                            'todo/01-calculator/TODO-02-windows-11-design.md', 'assets/fonts/OFL.txt',
                            'assets/fonts/Argon-OFL.txt', 'design/SPEC.md', 'tools/sanitize.sh',
                            'tests/test_public.py'):
                    dest = seed / rel
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(ROOT / rel, dest)
                for folder in ('docs/guide', 'docs/screenshots', 'identity'):
                    shutil.copytree(ROOT / folder, seed / folder)
                # Align seed README with the sibling SDK generator so only the planted edit drifts.
                program_pages.readme(seed, write=True, members=members)
                self.assertEqual(program_pages.check(seed, pictures=False, members=members), ([], []))
                good_readme = (seed / 'README.md').read_text(encoding='utf-8')
                mark = '<!-- page:what -->'
                head, sep, tail = good_readme.partition(mark)
                self.assertTrue(sep)
                mutated_tail = re.sub(r'([A-Za-z]+)', r'\1X', tail, count=1)
                self.assertNotEqual(mutated_tail, tail)
                stale_readme = head + sep + mutated_tail
                (seed / 'README.md').write_text(stale_readme, encoding='utf-8')

                self.assertEqual(git(seed, 'init', '-q', '-b', 'main').returncode, 0)
                self.assertEqual(git(seed, 'config', 'user.name', 'Test').returncode, 0)
                self.assertEqual(git(seed, 'config', 'user.email', 'test@example.com').returncode, 0)
                self.assertEqual(git(seed, 'add', '-A').returncode, 0)
                self.assertEqual(git(seed, 'commit', '-qm', 'seed').returncode, 0)
                self.assertEqual(git(far, 'init', '-q', '--bare', '-b', 'main').returncode, 0)
                self.assertEqual(git(seed, 'remote', 'add', 'origin', str(far)).returncode, 0)
                self.assertEqual(git(seed, 'push', '-q', 'origin', 'main').returncode, 0)
                self.assertEqual(git(tmp_path, 'clone', '-q', str(far), str(near)).returncode, 0)

                fact = program_pages.facts(near)
                address = fact['address'].rstrip('/') + '/'
                repo_slug = fact['repository'].removeprefix('https://github.com/')
                issues = []

                def fake_gh(command, **more):
                    if command[2] == 'create':
                        issues.append({'number': len(issues) + 1, 'title': program_repair.TITLE,
                                       'body': more['input'],
                                       'author': {'login': 'github-actions[bot]'}})
                    elif command[2] == 'edit':
                        issues[0]['body'] = more['input']
                    elif command[2] == 'close':
                        issues.clear()
                    return mock.Mock(stdout=json.dumps(issues))

                def fake_get(url, token=None):
                    if url.startswith(f'https://api.github.com/repos/{repo_slug}'):
                        body = {'description': fact['line'], 'homepage': fact['address'],
                                'topics': fact['topics']}
                        return 200, json.dumps(body).encode('utf-8')
                    if url.startswith(address):
                        files = program_pages.site(near, members=members)
                        rel = url.removeprefix(address).split('?', 1)[0]
                        if rel.startswith('nothing-is-here-'):
                            raw = files['404.html']
                            return 404, raw if isinstance(raw, bytes) else raw.encode('utf-8')
                        key = (rel + 'index.html') if (not rel or rel.endswith('/')) else rel
                        if key in files:
                            raw = files[key]
                            return 200, raw if isinstance(raw, bytes) else raw.encode('utf-8')
                        return 404, b'not found'
                    return 200, b''

                def run_repair(proof=(sys.executable, '-c', 'pass')):
                    real_check, real_tell = program_pages.check, program_repair.tell
                    argv = ['program_repair.py', str(near), '--repository', repo_slug, '--proof', *proof]
                    with mock.patch.object(sys, 'argv', argv), \
                            mock.patch.object(program_pages, 'check',
                                              lambda *a, **kw: real_check(*a, **{**kw, 'members': members,
                                                                                 'get': fake_get})), \
                            mock.patch.object(program_repair, 'tell',
                                              lambda *a, **kw: real_tell(*a, **{**kw, 'run': fake_gh})), \
                            contextlib.redirect_stdout(io.StringIO()):
                        return program_repair.main()

                # Boundary 1: interrupted immediately before push leaves main untouched and checkout clean.
                issues.append({'number': 1, 'title': program_repair.TITLE,
                               'body': 'A machine cannot put this right:\n\n    stale',
                               'author': {'login': 'github-actions[bot]'}})
                real_git = program_repair._git

                def interrupt_before_push(root, *arguments, **more):
                    if arguments[0] == 'push':
                        raise KeyboardInterrupt('interrupted before push')
                    return real_git(root, *arguments, **more)

                with mock.patch.object(program_repair, '_git', interrupt_before_push):
                    with self.assertRaises(KeyboardInterrupt):
                        run_repair()
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '1')
                self.assertEqual(git(near, 'status', '--porcelain').stdout.decode().strip(), '')
                self.assertEqual(len(issues), 1)
                self.assertEqual(run_repair(), 0)
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '2')
                self.assertEqual(git(far, 'show', 'main:README.md').stdout.decode('utf-8'), good_readme)
                # SDK 261861fb1 keeps the issue open on the repair run until a clean confirming run verifies deploy.
                self.assertEqual(len(issues), 1)
                # Refresh near so fake_get serves the deployed origin/main site on the confirming run.
                self.assertEqual(git(near, 'pull', '-q', '--rebase', 'origin', 'main').returncode, 0)
                self.assertEqual(run_repair(), 0)
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '2')
                self.assertEqual(issues, [])

                # Boundary 2: interrupted immediately after push keeps commit and next run closes issue with no dupe.
                self.assertEqual(git(seed, 'pull', '-q', '--rebase', 'origin', 'main').returncode, 0)
                (seed / 'README.md').write_text(stale_readme, encoding='utf-8')
                self.assertEqual(git(seed, 'add', 'README.md').returncode, 0)
                self.assertEqual(git(seed, 'commit', '-qm', 'stale again').returncode, 0)
                self.assertEqual(git(seed, 'push', '-q', 'origin', 'main').returncode, 0)
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '3')
                issues.append({'number': 2, 'title': program_repair.TITLE,
                               'body': 'A machine cannot put this right:\n\n    stale after push',
                               'author': {'login': 'github-actions[bot]'}})

                def interrupt_after_push(*_a, **_kw):
                    raise KeyboardInterrupt('interrupted after push')

                with mock.patch.object(program_repair, 'tell', interrupt_after_push):
                    with self.assertRaises(KeyboardInterrupt):
                        argv = ['program_repair.py', str(near), '--repository', repo_slug,
                                '--proof', sys.executable, '-c', 'pass']
                        real_check = program_pages.check
                        with mock.patch.object(sys, 'argv', argv), \
                                mock.patch.object(program_pages, 'check',
                                                  lambda *a, **kw: real_check(*a, **{**kw, 'members': members,
                                                                                     'get': fake_get})), \
                                contextlib.redirect_stdout(io.StringIO()):
                            program_repair.main()
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '4')
                self.assertEqual(git(far, 'show', 'main:README.md').stdout.decode('utf-8'), good_readme)
                self.assertEqual(len(issues), 1)
                self.assertEqual(git(near, 'pull', '-q', '--rebase', 'origin', 'main').returncode, 0)
                self.assertEqual(run_repair(), 0)
                self.assertEqual(git(far, 'rev-list', '--count', 'main').stdout.decode().strip(), '4')
                self.assertEqual(issues, [])
        finally:
            sys.dont_write_bytecode = prev_bytecode
            sys.path[:] = prev_path

    def test_the_pictures_are_those_of_brand(self):
        text = read('identity/README.md')
        commit = re.search(r'Impossible Brand at commit <!-- family commit [^>]+ -->`([0-9a-f]{40})`<!-- /family -->', text).group(1)
        rows = re.findall(r'^- `identity/([\w-]+\.png)`: SHA-256 <!-- family sum ([\w-]+\.png) -->`([0-9a-f]{64})`<!-- /family -->$', text, re.M)
        self.assertTrue(rows)
        for label_name, field_name, _ in rows:
            self.assertEqual(label_name, field_name)
        sums = {field_name: digest for _, field_name, digest in rows}
        pictures, brand = {path.name for path in (ROOT / 'identity').glob('*.png')}, str(ROOT.parent / 'Brand')
        self.assertEqual(sums.keys(), pictures - {'icon-64.png', 'icon-256.png'})
        for name, digest in sums.items():
            picture = (ROOT / 'identity' / name).read_bytes()
            self.assertEqual(hashlib.sha256(picture).hexdigest(), digest, name)
            if git(brand, 'rev-parse', 'HEAD').returncode == 0:  # only where Brand is beside this folder
                found = git(brand, 'show', f'{commit}:identity/programs/calculator/{name}')
                self.assertEqual(found.returncode, 0, f'Brand has no such picture, or has not fetched {commit}')
                self.assertEqual(found.stdout, picture, name)


if __name__ == '__main__':
    unittest.main()
