"""Exercise the two real Windows binaries and compare the whole first row."""
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_native as native

BUILD = Path(os.environ['IMPOSSIBLE_BUILD'])
CAPTURE = BUILD / 'Calculator-capture.exe'
DESIGN = native.design
REFERENCE = json.loads(DESIGN.LAYOUT.read_text(encoding="utf-8"))
WHOLE = ('standard', 'scientific', 'programmer', 'inactive-window', 'keep-on-top')  # their body is drawn too
PAGES = ('standard', 'scientific', 'programmer', 'date-calculation', 'add-to-a-date',
         'converter', 'settings', 'keep-on-top')


def invoke(folder, page='standard', theme='dark', exe=CAPTURE, extra=()):
    args = [native.windows_path(exe), '--design-state', page, '--theme', theme, '--out',
            native.windows_path(folder), *extra]
    native.launch(args, True, 12)


class Window(unittest.TestCase):
    def test_clipboard_frames(self):
        with tempfile.TemporaryDirectory(prefix='copy ', dir=native.capture_temp()) as temp:
            for theme in DESIGN.THEMES:
                frames = {}
                for state in ('standard', 'result-menu', 'copied', 'copy-failed',
                              'clipboard-pending', 'clipboard-pending-paste'):
                    out = Path(temp) / f'{state}-{theme}'
                    invoke(out, state, theme)
                    layout = json.loads((out / 'layout.json').read_text(encoding='utf-8'))[state]
                    if state == 'result-menu':
                        menu_info = layout['menu']
                        self.assertEqual(menu_info['label'], 'Copy')
                        self.assertEqual(menu_info['hint'], 'Ctrl+C')
                        self.assertEqual(menu_info['top'], 158)
                        self.assertEqual(menu_info['right'], 311)
                        self.assertTrue(menu_info['focused'])
                        self.assertGreater(menu_info['left'], 150)
                        self.assertLess(menu_info['left'], 250)
                        menu_box = menu_info
                    elif state != 'standard':
                        expected = {
                            'copied': 'Copied',
                            'copy-failed': 'Copy failed. Try again.',
                            'clipboard-pending': 'Copying\u2026 Press Esc to cancel',
                            'clipboard-pending-paste': 'Pasting\u2026 Press Esc to cancel',
                        }[state]
                        line = next(item for item in layout['items'] if item.get('text') == expected)
                        self.assertEqual(line['box'], [9, 72, 302, 24])
                        self.assertEqual(line['type'], [15, 400])
                    with Image.open(out / f'{state}-{theme}.png') as frame:
                        frames[state] = np.array(frame.convert('RGB'))
                # The right-aligned keyboard menu covers the right side of the memory row with visible command text.
                base = frames['standard']
                menu = frames['result-menu']
                left, right = int(menu_box['left']), int(menu_box['right'])
                self.assertGreater(np.count_nonzero(menu[158:185, left + 6:right - 6] != base[158:185, left + 6:right - 6]), 1000)
                self.assertGreater(int(np.ptp(menu[162:183, left + 10:left + 50])), 80)
                self.assertTrue(np.array_equal(menu[160:185, 15:60], base[160:185, 15:60]))
                for state in ('copied', 'copy-failed', 'clipboard-pending', 'clipboard-pending-paste'):
                    self.assertTrue(np.array_equal(frames[state][96:], base[96:]))
                    self.assertFalse(np.array_equal(frames[state][72:96], base[72:96]))
                self.assertFalse(np.array_equal(frames['copied'], frames['copy-failed']))
                self.assertFalse(np.array_equal(frames['clipboard-pending'], frames['clipboard-pending-paste']))
                self.assertFalse(np.array_equal(frames['clipboard-pending'], frames['copied']))
                self.assertFalse(np.array_equal(frames['clipboard-pending'], frames['copy-failed']))
                # Canonical pending-indicator view table derived from PAGES for D01 T02 s40.
                # Inside (verified across copy+paste at 100% dark/light and 200% dark):
                #   standard, scientific (normal, preview, error), programmer (Keypad, Bits), keep-on-top.
                # Outside (with reason):
                #   - date-calculation, add-to-a-date, converter, settings: no calculator expression/notice readout line.
                #   - scientific-edit: shares identical expr_rect draw path with scientific normal.
                #   - programmer-carry, programmer-shift: share identical programmer_paint expression line with programmer.
                #   - Pointer/touch cancel control (D01 T02 s46), cause-specific paste refusal (s41), screen-reader audit (s23).
                NON_READOUT_PAGES = frozenset({'date-calculation', 'add-to-a-date', 'converter', 'settings'})
                EXTRA_LAYOUTS = ('scientific-preview', 'scientific-error', 'programmer-bits')
                READOUT_BASE_PAGES = tuple(p for p in PAGES if p not in NON_READOUT_PAGES)
                PENDING_VIEWS = tuple(
                    (v, 260 if v.startswith('programmer') else 180)
                    for v in (*READOUT_BASE_PAGES, *EXTRA_LAYOUTS)
                )
                # Exhaustiveness guard: fails if any page is added to PAGES without coverage or explicit exclusion.
                self.assertEqual(set(READOUT_BASE_PAGES) | NON_READOUT_PAGES, set(PAGES))
                self.assertEqual(set(READOUT_BASE_PAGES) & NON_READOUT_PAGES, set())
                self.assertEqual(len(PENDING_VIEWS), 7)
                for view, pad_y in PENDING_VIEWS:
                    base_out = Path(temp) / f'{view}-base-{theme}'
                    invoke(base_out, view, theme)
                    with Image.open(base_out / f'{view}-{theme}.png') as frame:
                        view_base = np.array(frame.convert('RGB'))
                    pend_frames = {}
                    for op, pstate, expected in (
                        ('copy', 'clipboard-pending', 'Copying\u2026 Press Esc to cancel'),
                        ('paste', 'clipboard-pending-paste', 'Pasting\u2026 Press Esc to cancel'),
                    ):
                        p_out = Path(temp) / f'{view}-pend-{op}-{theme}'
                        native.launch(
                            [native.windows_path(CAPTURE), '--design-state', view, '--theme', theme,
                             '--pending', op, '--out', native.windows_path(p_out)],
                            True, 12,
                        )
                        p_layout = json.loads((p_out / 'layout.json').read_text(encoding='utf-8'))[pstate]
                        line = next(item for item in p_layout['items'] if item.get('text') == expected)
                        self.assertGreaterEqual(line['type'][0], 11)
                        self.assertLessEqual(line['type'][0], 15)
                        self.assertEqual(line['type'][1], 400)
                        x0, y0, w_box, h_box = [int(round(v)) for v in line['box']]
                        with Image.open(p_out / f'{pstate}-{theme}.png') as frame:
                            p_arr = np.array(frame.convert('RGB'))
                        self.assertGreater(
                            np.count_nonzero(p_arr[y0:y0 + h_box, x0:x0 + w_box] != view_base[y0:y0 + h_box, x0:x0 + w_box]),
                            15, f'{view} {op} {theme} did not paint pending cue',
                        )
                        self.assertTrue(np.array_equal(p_arr[pad_y:], view_base[pad_y:]),
                                        f'{view} {op} {theme} moved keypad rows')
                        pend_frames[op] = p_arr
                    self.assertFalse(np.array_equal(pend_frames['copy'], pend_frames['paste']),
                                     f'{view} {theme} copy and paste frames identical')
                    if theme == 'dark':
                        b200_out = Path(temp) / f'{view}-base-200-{theme}'
                        b200_out.mkdir()
                        native.launch(
                            [native.windows_path(CAPTURE), '--design-state', view, '--theme', theme,
                             '--scale', '200', '--out', native.windows_path(b200_out)],
                            True, 12,
                        )
                        with Image.open(b200_out / f'{view}-{theme}.png') as frame:
                            base_200 = np.array(frame.convert('RGB'))
                        pend_200 = {}
                        for op, pstate in (('copy', 'clipboard-pending'), ('paste', 'clipboard-pending-paste')):
                            p200_out = Path(temp) / f'{view}-pend-{op}-200-{theme}'
                            p200_out.mkdir()
                            native.launch(
                                [native.windows_path(CAPTURE), '--design-state', view, '--theme', theme,
                                 '--scale', '200', '--pending', op, '--out', native.windows_path(p200_out)],
                                True, 12,
                            )
                            with Image.open(p200_out / f'{pstate}-{theme}.png') as frame:
                                arr_200 = np.array(frame.convert('RGB'))
                            self.assertGreater(
                                np.count_nonzero(
                                    arr_200[y0 * 2:(y0 + h_box) * 2, x0 * 2:(x0 + w_box) * 2]
                                    != base_200[y0 * 2:(y0 + h_box) * 2, x0 * 2:(x0 + w_box) * 2]
                                ),
                                30, f'{view} {op} 200% did not paint pending cue',
                            )
                            self.assertTrue(np.array_equal(arr_200[pad_y * 2:], base_200[pad_y * 2:]),
                                            f'{view} {op} 200% moved keypad rows')
                            pend_200[op] = arr_200
                        self.assertFalse(np.array_equal(pend_200['copy'], pend_200['paste']),
                                         f'{view} 200% copy and paste frames identical')
            # Verify copied-state capture does not depend on host GetClipboardSequenceNumber() != 0.
            sdk_tools = str(native.sdk_tools())
            if sdk_tools not in sys.path:
                sys.path.insert(0, sdk_tools)
            import private_station
            priv_out = Path(temp) / 'copied-private'
            res = private_station.run(
                [native.windows_path(CAPTURE), '--design-state', 'copied', '--theme', 'dark',
                 '--out', native.windows_path(priv_out)],
                timeout=20, capture_output=True, text=True,
            )
            self.assertEqual(res.returncode, 0, (res.stdout or '') + (res.stderr or ''))
            priv_layout = json.loads((priv_out / 'layout.json').read_text(encoding='utf-8'))['copied']
            self.assertTrue(any(item.get('text') == 'Copied' for item in priv_layout['items']))

    KEYS = [item for item in REFERENCE['standard']['items'] if (item.get('text') or '-') in '0123456789CE%']

    def in_place(self, usual, other):
        """Made as small as the usual one, a picture fits best where each key stands, not two pixels beside it."""
        one = np.array(usual).astype(float)
        small = np.array(other.resize(usual.size, Image.BOX)).astype(float)
        for item in self.KEYS:
            left, top, width, height = map(int, item['box'])
            key = one[top:top + height, left:left + width]
            far = {(x, y): np.abs(small[top + y:top + y + height, left + x:left + x + width] - key).mean()
                   for x in range(-4, 5) for y in range(-4, 5)}
            x, y = min(far, key=far.get)
            self.assertLessEqual(max(abs(x), abs(y)), 1, (item['text'], other.size))

    def sharp(self, usual, large):
        """Drawn at its scale: inside each digit it is not the usual picture made larger, in blocks or soft, which
        would be 0 here. Only the thin C differs by 4 to 6, where its edges happen to fall together."""
        two = np.array(large).astype(float)
        for way in (Image.NEAREST, Image.BILINEAR):
            enlarged = np.array(usual.resize(large.size, way)).astype(float)
            for item in self.KEYS:
                left, top, width, height = item['box']
                inside = (slice(int(2 * top + height / 2), int(2 * top + height * 1.5)),
                          slice(int(2 * left + width * .7), int(2 * left + width * 1.3)))
                self.assertGreater(np.abs(two - enlarged)[inside].mean(), 3 if item['text'] == 'C' else 5, item['text'])

    def test_a_picture_of_another_scale(self):
        """tools/program_pages.py of the SDK takes the pictures of the README this way, in a folder that is there."""
        def take(folder, state, theme, scale):
            native.launch([native.windows_path(CAPTURE), '--design-state', state, '--theme', theme, '--scale', scale,
                           '--out', native.windows_path(folder)], True, 12)
        with tempfile.TemporaryDirectory(prefix='scaled ', dir=native.capture_temp()) as temp:
            seen, looks = set(), {}
            named = {('100', 'light'): (320, 481), ('100', 'dark'): (320, 481), ('125', 'dark'): (400, 601),
                     ('150', 'dark'): (480, 722), ('200', 'light'): (640, 962), ('200', 'dark'): (640, 962),
                     ('500', 'light'): (1600, 2405)}
            rest = {(str(scale), 'light'): (scale * 16 // 5, (scale * 481 + 50) // 100)
                    for scale in range(125, 500, 25) if scale != 200}  # every other step that Windows offers
            for (scale, theme), size in {**named, **rest}.items():
                folder = Path(temp) / f'{scale}-{theme}'
                folder.mkdir()
                take(folder, 'standard', theme, scale)
                picture = folder / f'standard-{theme}.png'
                self.assertEqual(set(folder.iterdir()), {picture, folder / f'standard-{theme}.png.lock'})
                with Image.open(picture) as image:
                    self.assertEqual(image.size, size)
                    looks[scale, theme] = image.convert('L')
                self.in_place(looks['100', theme], looks[scale, theme])
                seen.add(picture.read_bytes())
                with self.assertRaises(ValueError):  # it never writes over a file
                    take(folder, 'standard', theme, scale)
            self.assertEqual(len(seen), len(named) + len(rest))
            for theme in DESIGN.THEMES:
                self.sharp(looks['100', theme], looks['200', theme])
                for way in (Image.NEAREST, Image.BILINEAR):
                    with self.assertRaises(AssertionError):
                        self.sharp(looks['100', theme], looks['100', theme].resize((640, 962), way))
                beside = ImageChops.offset(looks['200', theme], 4, 0)
                with self.assertRaises(AssertionError):
                    self.in_place(looks['100', theme], beside)
            invoke(Path(temp) / 'usual', 'standard', 'light')
            self.assertIn((Path(temp) / 'usual' / 'standard-light.png').read_bytes(), seen)
            empty = Path(temp) / 'empty'
            empty.mkdir()
            hist = Path(temp) / 'history-200'
            hist.mkdir()
            take(hist, 'history', 'light', '200')
            with Image.open(hist / 'history-light.png') as image:
                self.assertEqual(image.size, (1120, 962))
            for scale in ('', '0', '99', '112', '501', '0200', '200%', '2e2', '99999999999'):
                with self.subTest(scale=scale), self.assertRaises(ValueError):
                    take(empty, 'standard', 'light', scale)
            self.assertFalse(list(empty.iterdir()))

    def test_pinned_sdk_screenshot_uses_windows_temp(self):
        """Exercise the pinned SDK's screenshot capture with TMPDIR unset, so WSL UNC regressions fail here."""
        tools = native.sdk_tools()
        sys.path.insert(0, str(tools))
        try:
            import program_pages
            saved = os.environ.pop('TMPDIR', None)
            try:
                picture = program_pages._take(CAPTURE, 'standard', 'light', 100)
            finally:
                if saved is not None:
                    os.environ['TMPDIR'] = saved
        finally:
            sys.path.pop(0)
        self.assertGreater(len(picture), 0)
        with Image.open(io.BytesIO(picture)) as image:
            self.assertEqual(image.size, (320, 481))

    def test_backspace(self):
        ref = REFERENCE['standard']
        index = next(i for i, item in enumerate(ref['items']) if item['name'] == 'Backspace')
        with tempfile.TemporaryDirectory(prefix='erase ', dir=native.capture_temp()) as temp:
            pair = []
            for theme in DESIGN.THEMES:
                out = Path(temp) / theme
                invoke(out, theme=theme)
                name = f'standard-{theme}'
                pair.append(native.capture_files(out, name, 'standard', ref['size'], Path(temp)))

                def crop(path):
                    with Image.open(path) as frame:
                        return DESIGN.part(np.array(frame.convert('RGB')), ref, False, 'Backspace')

                expected, part = crop(DESIGN.FRAMES / f'{name}.png')
                with Image.open(out / f'{name}.png') as frame:
                    drawn, live = DESIGN.part(np.array(frame.convert('RGB')), pair[-1], False, 'Backspace')
                self.assertEqual(live['size'], part['size'])
                self.assertIsNone(DESIGN.compare_frame(expected, drawn, part, (0, 0)), name)
                self.assertEqual([x['name'] for x in part['items']], ['Backspace', 'symbol'])
                for wrong in (np.full_like(drawn, drawn[10, 10]), np.fliplr(drawn)):
                    self.assertGreater(DESIGN.undrawn(expected, wrong, part)[1], DESIGN.LIMITS['drawn'])
            actual = native.join(*pair)
            start = next(i for i, item in enumerate(actual['items']) if item['name'] == 'Backspace')
            got = dict(actual, items=actual['items'][start:start+2])
            want = dict(ref, items=ref['items'][index:index+2])
            self.assertEqual([i['name'] for i in got['items']], ['Backspace', 'symbol'])
            self.assertIsNone(DESIGN.compare_layout(want, got))

    def test_backspace_source(self):
        source = (ROOT / 'src/paint.c').read_text(encoding='utf-8')
        self.assertIn('IM_ICON_CALCULATOR_BACKSPACE', source)
        for path in (ROOT / 'src').glob('*.[ch]'):
            self.assertNotRegex(path.read_text(encoding='utf-8'), r'⌫|<path |im_path_(?:seg|move|line|draw)|M2 9L6')

    def test_first_rows(self):
        with tempfile.TemporaryDirectory(prefix='calculator rows ', dir=native.capture_temp()) as temp:
            for page in (*PAGES, 'inactive-window'):
                with self.subTest(page=page):
                    ref = REFERENCE[page]
                    items = [] if page == 'keep-on-top' else [
                        dict(item, box=[x, y - 32, w, h]) for item in ref['items']
                        for x, y, w, h in [item['box']] if 32 <= y and y+h <= 72]
                    want = {'size': [ref['size'][0], 40], 'items': items}
                    pair = []
                    for theme in DESIGN.THEMES:
                        key = f'{page}-{theme}'
                        folder = Path(temp) / key
                        invoke(folder, page, theme)
                        pair.append(native.capture_files(folder, key, page, ref['size'], Path(temp)))
                        with Image.open(DESIGN.FRAMES / f'{key}.png') as expected_frame, \
                                Image.open(folder / f'{key}.png') as actual_frame:
                            expected_pixels = np.array(expected_frame.convert('RGB'))
                            actual_pixels = np.array(actual_frame.convert('RGB'))
                            x = 53 if page in ('date-calculation', 'add-to-a-date') else 16
                            icon_error = np.abs(expected_pixels[8:24, x:x+16].astype(int)
                                                - actual_pixels[8:24, x:x+16])
                            self.assertLess(icon_error.mean(), 6, key)
                            if page != 'keep-on-top':
                                # Acceptance measures ink on the label and frame error over the whole bar.
                                bar = dict(size=[ref['size'][0], 32], items=[ref['items'][1]])
                                self.assertIsNone(DESIGN.compare_frame(expected_pixels[:32], actual_pixels[:32], bar), key)
                            if page in WHOLE:
                                self.assertIsNone(DESIGN.compare_frame(expected_pixels, actual_pixels, ref), key)
                        if items:
                            def row(path):
                                with Image.open(path) as frame:
                                    return np.array(frame.convert('RGB'))[32:72]
                            expected = row(DESIGN.FRAMES / f'{key}.png')
                            drawn = row(folder / f'{key}.png')
                            self.assertIsNone(DESIGN.compare_frame(expected, drawn, want, (0, 0)), key)
                            if page == 'standard':
                                with Image.open(DESIGN.FRAMES / f'{key}.png') as image:
                                    reference, layout = DESIGN.part(np.array(image.convert('RGB')), ref, True, None)
                                with Image.open(folder / f'{key}.png') as image:
                                    frame = np.array(image.convert('RGB'))[32:]
                                self.assertIsNone(DESIGN.compare_frame(reference, frame, layout, (0, 0)))
                            # Each named button contains its own symbol. Compare it in that local box.
                            for item in items:
                                if item['name'] == 'symbol':
                                    continue
                                name = item['name']
                                crop, part = DESIGN.part(expected, want, False, name)
                                actual_crop, _ = DESIGN.part(drawn, want, False, name)
                                fault = DESIGN.compare_frame(crop, actual_crop, part, (0, 0))
                                self.assertIsNone(fault, f'{key} {name}: {fault}')
                    actual = native.join(*pair)
                    full = page in WHOLE
                    if full:
                        self.assertEqual([i['name'] for i in actual['items']], [i['name'] for i in ref['items']])
                        self.assertIsNone(DESIGN.compare_layout(ref, actual))
                    if full and page != 'keep-on-top':
                        title = actual['items'][1]
                        for change in ([], [dict(title, box=[49, 8, 53, 16])], [dict(title, type=[13, 400])]):
                            broken = dict(actual, items=actual['items'][:1] + change + actual['items'][2:])
                            self.assertIsNotNone(DESIGN.compare_layout(ref, broken))
                    count = 1 if page == 'keep-on-top' else 2
                    header = ref['items'][:count]
                    self.assertIsNone(DESIGN.compare_layout(dict(ref, items=header),
                                                            dict(actual, items=actual['items'][:count])))
                    actual['items'] = actual['items'][count:count + len(items)] if full else actual['items'][count:]
                    for item in actual['items']:
                        item['box'][1] -= 32
                    actual['size'][1] = 40
                    self.assertEqual([item['name'] for item in items], [item['name'] for item in actual['items']])
                    self.assertIsNone(DESIGN.compare_layout(want, actual))

    def test_clipboard_isolated(self):
        sdk_tools = str(native.sdk_tools())
        if sdk_tools not in sys.path:
            sys.path.insert(0, sdk_tools)
        import private_station
        python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
        with tempfile.TemporaryDirectory(prefix='clip-iso ', dir=native.capture_temp()) as temp:
            res = private_station.run(
                [python, '-I', '-B', native.windows_path(ROOT / 'tests/clipboard_holder.py'),
                 native.windows_path(BUILD / 'standard-tests.exe'), native.windows_path(Path(temp))],
                timeout=80, capture_output=True, text=True,
            )
            self.assertEqual(res.returncode, 0, (res.stdout or '') + (res.stderr or ''))
            bench_lines = [ln for ln in (res.stdout or '').splitlines() if ln.startswith('BENCH: clipboard_isolated ')]
            self.assertTrue(bench_lines, f'missing BENCH line in output:\n{res.stdout}')
            for ln in bench_lines:
                print(ln, flush=True)

    def test_native_window_walk(self):
        # Each walk also maximises, minimises and restores, and the window must return to its exact rectangle.
        python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
        for mode in ('--minimum', '--resized', '--small'):
            with self.subTest(mode=mode):
                native.launch([python, '-I',
                               native.windows_path(Path(__file__).resolve().with_name('capture_switch.py')),
                               native.windows_path(BUILD / 'Calculator.exe'), mode], True, 15)

    def test_native_dpi_change(self):
        # Windows changes the DPI itself as the window reaches a monitor with another scale, there and back.
        python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
        try:
            native.launch([python, '-I',
                           native.windows_path(Path(__file__).resolve().with_name('capture_switch.py')),
                           native.windows_path(BUILD / 'Calculator.exe'), '--dpi'], True, 15)
        except ValueError as error:
            if str(error) != 'capture exited 3':
                raise
            self.skipTest('every monitor here has the same scale')

    def test_capture(self):
        with tempfile.TemporaryDirectory(prefix='capture output ', dir=native.capture_temp()) as temp:
            folder = Path(temp) / "output pair"
            for options in [dict(exe=BUILD / 'Calculator.exe'), dict(page='unknown'),
                            dict(theme='wrong'), dict(extra=('--out', temp))]:
                with self.assertRaises(ValueError):
                    invoke(folder, **options)
                self.assertFalse(list(Path(temp).iterdir()))
            for args in [[], ['--design-state'], ['--theme', 'light'],
                         ['--design-state', 'standard', '--out', temp, '--theme', 'dark'],
                         ['--design-state', 'standard', '--theme', 'dark', '--out', '']]:
                with self.assertRaises(ValueError):
                    native.launch([native.windows_path(CAPTURE), *args], True, 12)
                self.assertFalse(list(Path(temp).iterdir()))
            folder.mkdir()
            with self.assertRaises(ValueError):
                invoke(folder)
            self.assertFalse(list(folder.iterdir()))
            for name in ('layout.json', 'standard-dark.png', 'unrelated.txt'):
                occupied = folder / name
                occupied.write_bytes(b'keep')
                with occupied.open('rb') as held:
                    with self.assertRaises(ValueError):
                        invoke(folder)
                    self.assertEqual(held.read(), b'keep')
                self.assertEqual(list(folder.iterdir()), [occupied])
                self.assertEqual(occupied.read_bytes(), b'keep')
                occupied.unlink()
            folder.rmdir()

            def capture():
                invoke(folder)
                return {file.name: file.read_bytes() for file in folder.iterdir()}
            first = capture()
            for file in folder.iterdir():
                file.unlink()
            folder.rmdir()
            self.assertEqual(first, capture())
