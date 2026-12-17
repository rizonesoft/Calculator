"""Keep palette definitions central and browser measurements complete."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Surface(unittest.TestCase):
    def test_colours(self):
        for path in (ROOT / "src").rglob("*"):
            if path.suffix in (".c", ".h") and path.name != "colours.c":
                self.assertNotRegex(path.read_text(encoding="utf8"), r"(?i)\b0x[0-9a-f]{6,8}\b", path.name)

    def test_browser_cases(self):
        layouts = json.loads((ROOT / "design/layout.json").read_text(encoding="utf8"))
        cases = {(ord(c), *item["type"]) for state in layouts.values() for item in state["items"]
                 if "type" in item for c in item["text"]}
        rows = (ROOT / "tests/advances.inc").read_text().splitlines()
        self.assertEqual(sorted(cases), [tuple(map(int, re.findall(r"\d+", row)[:3]))
                                         for row in rows if row.startswith("{")])
