"""Write what docs/guide/ says as test vectors for the engine: the examples, and the keys of the buttons.

    python3 tests/guide_fixture.py docs/guide <header to write>
"""
import json
from pathlib import Path
import re
import sys

SHIFT, CTRL = 1, 2  # PAD_SHIFT_MOD and PAD_CTRL_MOD of engine/layout.h
KEYS = {'Enter': 13, 'Backspace': 8, 'Delete': 46, 'Esc': 27, 'F9': 120}  # the codes of Windows

SPECIAL = {**KEYS, 'Tab': 9, 'Space': 32, 'End': 35, 'Home': 36, 'Left': 37, 'Up': 38, 'Right': 39, 'Down': 40,
           'Menu key': 93, 'F10': 121}
MODIFIERS = {'Shift': 'IM_MOD_SHIFT', 'Ctrl': 'IM_MOD_CTRL', 'Alt': 'IM_MOD_ALT'}


def tables(text):
    """The rows of each table by its first heading, and the text outside them."""
    found, rest, name = {}, [], None
    for line in text.splitlines():
        cells = [cell.strip() for cell in line.strip().strip('|').split(' | ')]
        if not line.lstrip().startswith('|'):
            name = None
            rest.append(line)
        elif name is None:
            name = cells[0]
            found.setdefault((name, *cells[1:]), [])
            heads = (name, *cells[1:])
        elif not re.fullmatch(r'[| :-]+', line):
            found[heads].append(cells)
    return found, '\n'.join(rest)


def examples(text):
    """The labels of the keys and what the display shows. A row that no test would press is refused, and the words
    outside the tables are held by READ of tests/test_public.py."""
    found = tables(text)[0]
    rows = found.pop(('You press', 'It shows'), [])
    bad = [' | '.join(row) for row in rows
           if len(row) != 2 or not row[1] or not re.fullmatch(r'`[^`]+`( `[^`]+`)*', row[0])]
    if bad or found or not rows:
        raise ValueError(f'no example that can be pressed: {(bad or [*found] or ["none"])[0]}')
    return [(re.findall(r'`([^`]+)`', keys), shown) for keys, shown in rows]


def codes(key):
    """The input of one key as (typed text, code, modifiers)."""
    if key == 'your decimal sign':  # the window makes it a point
        return []
    if key in KEYS:
        return [(False, KEYS[key], 0)]
    if held := re.fullmatch(r'Ctrl\+(.)', key):
        both = {'+': (0x6b, 0xbb), '-': (0x6d, 0xbd)}  # beside the numbers, and in the rows of letters
        return [(False, code, CTRL) for code in both.get(held[1], (ord(held[1]),))]
    if len(key) != 1:
        raise ValueError(f'no such key: {key}')
    return [(True, ord(way), mods) for way in sorted({key, key.lower()}) for mods in (0, SHIFT)]


def bindings(text):
    """Every input that docs/guide/keys.md names for a button, with the label of that button."""
    rows = tables(text)[0][('Keyboard', 'Button')]
    digits = ['0 to 9', '`0` to `9`']
    if rows.count(digits) != 1 or not any('your decimal sign' in key and label == '`.`' for key, label in rows):
        raise ValueError('the digits and your decimal sign each need their row')
    pairs = [(one, label) for key, label in rows if [key, label] != digits for one in key.split(' or ')]
    pairs += [(digit, f'`{digit}`') for digit in '0123456789']
    found = [(*code, label.strip('`')) for key, label in pairs for code in codes(key)]
    twice = {code[:3] for code in found if sum(one[:3] == code[:3] for one in found) > 1}
    if twice:
        raise ValueError(f'a key with two buttons: {sorted(twice)[0]}')
    return found


def window_keys(text):
    """Every input that docs/guide/keys.md names for the window, as (code, names of the modifiers)."""
    found, rows = [], tables(text)[0][('Keyboard', 'What it does')]
    if len({keys for keys, _ in rows}) != len(rows):
        raise ValueError('a key of the window with two rows')
    for keys, _ in rows:
        for one in keys.removesuffix(' in the small window').replace('Arrow keys', 'Left, Up, Right, Down').split(', '):
            *held, key = one.split('+')
            if not (key in SPECIAL or re.fullmatch('[A-Z0-9]', key)) or not MODIFIERS.keys() >= {*held}:
                raise ValueError(f'no such key: {one}')
            found.append((SPECIAL.get(key) or ord(key), ' | '.join(MODIFIERS[name] for name in held) or '0'))
    return found


def text_of(folder, name):
    path = Path(folder) / name
    try:
        return path.read_text(encoding='utf-8')
    except (OSError, UnicodeError) as error:
        raise ValueError(f'{path}: cannot be read: {error}') from None


def main(folder, out):
    quoted = lambda text: json.dumps(text, ensure_ascii=False)
    pressed = [f"{{{quoted(chr(10).join(keys))}, {quoted(shown)}}}"
               for keys, shown in examples(text_of(folder, 'standard.md'))]
    keys = [f"{{{str(typed).lower()}, {code}, {mods}, {quoted(label)}}}"
            for typed, code, mods, label in bindings(text_of(folder, 'keys.md'))]
    window = [f'{{{code}, {mods}}}' for code, mods in window_keys(text_of(folder, 'keys.md'))]
    lines = [f"#define {name} \\\n    " + ', \\\n    '.join(rows) + '\n'
             for name, rows in (('GUIDE_EXAMPLES', pressed), ('GUIDE_KEYS', keys), ('GUIDE_WINDOW', window))]
    Path(out).write_text('\n'.join(lines), encoding='utf-8')


if __name__ == '__main__':
    try:
        main(*sys.argv[1:])
    except ValueError as error:
        raise SystemExit(f'docs/guide: {error}') from None
