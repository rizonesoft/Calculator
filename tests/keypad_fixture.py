"""Generate independent 96 DPI test vectors from the approved client coordinates."""

import json
import sys
from pathlib import Path

layouts = json.loads(Path(sys.argv[1]).read_text(encoding="utf-8"))
with Path(sys.argv[2]).open("w", encoding="utf-8") as output:
    for mode, top in (
        ("standard", 156),
        ("scientific", 156),
        ("programmer", 302),
        ("converter", 306),
        ("keep-on-top", 104),
    ):
        keys = [
            item
            for item in layouts[mode]["items"]
            if item["box"][1] >= top and item["box"][3] >= 34
        ]
        print("{", file=output)
        for key in keys:
            label = key.get("text", key["name"])
            label = {"Backspace": "⌫", "Swap units": "⇅"}.get(label, label)
            box = ", ".join(str(round(x * 60)) for x in key["box"])
            print(
                f"    {{{json.dumps(label, ensure_ascii=False)}, {{{box}}}}},",
                file=output,
            )
        print("},", file=output)
