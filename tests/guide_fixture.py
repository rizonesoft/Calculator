"""Write the examples of docs/guide/standard.md as test vectors: the labels of the keys, and what the display shows."""
import json
from pathlib import Path
import re
import sys


def examples(text):
    rows = re.findall(r'^\| (`.+`) \| ([^|]+) \|$', text, re.M)
    return [(re.findall(r'`([^`]+)`', keys), shown.strip()) for keys, shown in rows]


if __name__ == '__main__':
    found = examples(Path(sys.argv[1]).read_text(encoding='utf-8'))
    if not found:
        raise SystemExit(f'{sys.argv[1]}: has no examples')
    with Path(sys.argv[2]).open('w', encoding='utf-8') as output:
        for keys, shown in found:
            print(f"    {{{json.dumps(chr(10).join(keys), ensure_ascii=False)}, {json.dumps(shown, ensure_ascii=False)}}},",
                  file=output)
