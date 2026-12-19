"""Exercise the two real Windows binaries and compare the whole first row."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import check_native as native

BUILD = Path(os.environ['IMPOSSIBLE_BUILD'])
CAPTURE = BUILD / 'Calculator-capture.exe'
DESIGN = native.design
REFERENCE = json.loads(DESIGN.LAYOUT.read_text(encoding="utf-8"))
PAGES = ('standard', 'scientific', 'programmer', 'date-calculation', 'add-to-a-date',
         'converter', 'settings', 'keep-on-top')


def invoke(folder, page='standard', theme='dark', exe=CAPTURE, extra=()):
    args = [native.windows_path(exe), '--design-state', page, '--theme', theme, '--out',
            native.windows_path(folder), *extra]
    native.launch(args, True, 12)


class Window(unittest.TestCase):
    def test_first_rows(self):
        with tempfile.TemporaryDirectory(prefix='calculator rows ', dir=native.capture_temp()) as temp:
            for page in PAGES:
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
                        if items:
                            def row(path):
                                with Image.open(path) as frame:
                                    return np.array(frame.convert('RGB'))[32:72]
                            expected = row(DESIGN.FRAMES / f'{key}.png')
                            drawn = row(folder / f'{key}.png')
                            self.assertIsNone(DESIGN.compare_frame(expected, drawn, want, (0, 0)), key)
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
                    for item in actual['items']:
                        item['box'][1] -= 32
                    actual['size'][1] = 40
                    self.assertEqual([item['name'] for item in items], [item['name'] for item in actual['items']])
                    self.assertIsNone(DESIGN.compare_layout(want, actual))

    def test_switch_releases_native_capture(self):
        python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
        native.launch([python, '-I', native.windows_path(Path(__file__).resolve().with_name('capture_switch.py')),
                       native.windows_path(BUILD / 'Calculator.exe')], True, 15)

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
