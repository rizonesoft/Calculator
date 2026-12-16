"""Compare the offline preview's controls with the pinned Impossible SDK artwork."""
import json
from pathlib import Path
import subprocess
import sys

root = Path(__file__).resolve().parents[1]
sdk = Path(sys.argv[1]) if len(sys.argv) > 1 else root.parent / "SDK"
pin = json.loads((root / "sdk.json").read_text())["commit"]
preview = (root / "design/calculator.html").read_text()
for name in ("Brightness", "QuietHours", "History", "Delete", "ChevronDownSmall"):
    style = "regular"
    path = f"icons/{style}/{name}.20.svg"
    svg = subprocess.check_output(["git", "-C", sdk, "show", f"{pin}:{path}"], text=True).strip()
    if f"const {name} = '{svg}'" not in preview:
        sys.exit(f"Preview differs from {path} at {pin}")
print("All five symbols match the SDK pin.")
