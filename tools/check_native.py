"""Capture Calculator in isolated directories, then run the approved comparison."""
import argparse
import hashlib
import io
import json
import os
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "design"))
import check_design as design

TIMEOUT = 30


def windows_path(path):
    if os.name == "nt":
        return str(path)
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True, timeout=5).strip()


def launch(command, windows, timeout):
    if windows:
        python = sys.executable if os.name == "nt" else os.environ.get("WINDOWS_PYTHON", "python.exe")
        command = [python, "-I", windows_path(ROOT / "tools/windows_capture.py"), str(timeout), *command]
    process = subprocess.Popen(command, stdin=subprocess.PIPE, start_new_session=os.name != "nt")
    try:
        status = process.wait(timeout=timeout + (5 if windows else 0))
    finally:
        process.stdin.close()  # Windows job owner also exits on pipe closure.
        if windows and process.poll() is None:
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
        if not windows:
            try:
                os.killpg(process.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        process.wait()
    if status == 124:
        raise TimeoutError(f"timed out after {timeout} seconds")
    if status:
        raise ValueError(f"capture exited {status}")


def read_output(path, maximum):
    if (path.is_symlink() or not path.is_file() or path.stat().st_nlink != 1
            or path.stat().st_size > maximum):
        raise ValueError(f"invalid, missing or oversized output {path}")
    with path.open("rb") as stream:
        data = stream.read(maximum + 1)
    if len(data) > maximum:
        raise ValueError(f"oversized output {path}")
    return data


def write(path, data):
    with path.open("xb") as stream:
        stream.write(data)


def difference(folder, key, image):
    with Image.open(design.FRAMES / f"{key}.png") as ref:
        ref = ref.convert("RGB")
    size = tuple(map(max, ref.size, image.size))
    box = (0, 0, *size)
    delta = ImageChops.difference(ref.crop(box), image.crop(box))
    path = folder / f"{key}-diff.png"
    with path.open("xb") as stream:
        delta.save(stream, "PNG")
    print(f"{key} difference: {path}", flush=True)


def capture_files(out, key, state, size, folder):
    if out.is_symlink() or out.is_junction():
        raise ValueError("linked capture directory")
    data = read_output(out / f"{key}.png", 16 << 20)
    if not data.endswith(b"\0\0\0\0IEND\xaeB`\x82"):
        raise ValueError("incomplete PNG")
    with Image.open(io.BytesIO(data), formats=["PNG"]) as probe:
        if max(probe.size) > 4096 or probe.mode not in ("RGB", "RGBA") or probe.n_frames != 1:
            raise ValueError("invalid PNG dimensions or format")
        probe.verify()
    with Image.open(io.BytesIO(data)) as frame:
        if frame.mode == "RGBA" and frame.getextrema()[3] != (255, 255):
            raise ValueError("nonopaque PNG")
        image = frame.convert("RGB")
    if list(image.size) != size:
        difference(folder, key, image)
        raise ValueError(f"image size {image.size}, expected {size}")
    layout = json.loads(read_output(out / "layout.json", 4 << 20))
    if not isinstance(layout, dict) or list(layout) != [state]:
        raise ValueError(f"expected one layout named {state}")
    entry = layout[state]
    if not isinstance(entry, dict) or entry.get("size") != size or not isinstance(entry.get("items"), list):
        raise ValueError(f"wrong layout or size, expected {size}")
    for item in entry["items"]:
        if not isinstance(item, dict) or not isinstance(item.get("name"), str) or not design.has_box(item):
            raise ValueError(f"malformed layout item {item!r}")
    write(folder / f"{key}.png", data)
    return entry


def join(dark, light):
    if len(dark["items"]) != len(light["items"]):
        raise ValueError("different element counts between themes")
    for first, second in zip(dark["items"], light["items"]):
        for field in ("ink", "fill"):
            a, b = first.get(field), second.get(field)
            if isinstance(a, str) and isinstance(b, str):
                first[field] = second[field] = [a, b]
        if first != second:
            raise ValueError(f"layout differs between themes at {first['name']}")
    return dark


def digest(program):
    with program.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def run(program, requested, restrictions, scratch=None, timeout=TIMEOUT):
    want = json.loads(design.LAYOUT.read_text(encoding="utf-8"))
    states = [design.slug(name) for name in requested] or list(want)
    if len(states) != len(set(states)) or not set(states) <= want.keys():
        raise ValueError(f"duplicate or unknown states: {states}")
    program = program.absolute()
    if program.is_symlink() or not program.is_file():
        raise ValueError(f"missing or linked program {program}")
    identity = digest(program)
    folder = Path(tempfile.mkdtemp(prefix="calculator-native-", dir=scratch)).absolute()
    print(f"Candidate: {folder}", flush=True)
    windows = os.name == "nt" or program.suffix.lower() == ".exe"
    command = [windows_path(program)] if windows else [str(program)]
    if program.suffix.lower() == ".py":
        command.insert(0, sys.executable)

    def check_build():
        if digest(program) != identity:
            raise ValueError("program changed during comparison")

    layouts = {}
    for state in states:
        pair = []
        for theme in design.THEMES:
            key = f"{state}-{theme}"
            out = folder / key
            out.mkdir()
            try:
                check_build()
                launch([*command, "--design-state", state, "--theme", theme, "--out",
                        windows_path(out) if windows else str(out)], windows, timeout)
                check_build()
                pair.append(capture_files(out, key, state, want[state]["size"], folder))
            except (ValueError, OSError, TypeError, subprocess.SubprocessError) as exc:
                raise ValueError(f"{key}: {exc}") from exc
        try:
            layouts[state] = join(*pair)
        except ValueError as exc:
            raise ValueError(f"{state}: {exc}") from exc
    write(folder / "layout.json", json.dumps(layouts, allow_nan=False).encode())
    check_build()
    result = subprocess.run([sys.executable, str(design.HERE / "check_design.py"), "--candidate",
                             str(folder), "--states", *states, *restrictions], check=False, stdout=subprocess.PIPE, text=True)
    check_build()
    print(result.stdout, end="")
    if result.returncode:
        for state in states:
            for theme in design.THEMES:
                key = f"{state}-{theme}"
                if f"{key}:" in result.stdout or f"{state}:" in result.stdout:
                    with Image.open(folder / f"{key}.png") as image:
                        difference(folder, key, image.convert("RGB"))
        return 1
    return 0


def main():
    build = Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build" / ("windows" if os.name == "nt" else "linux")))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("states", nargs="*")
    parser.add_argument("--program", type=Path, default=build / "Calculator.exe")
    parser.add_argument("--below-title", action="store_true")
    parser.add_argument("--within")
    args = parser.parse_args()
    options = ["--below-title"] if args.below_title else []
    if args.within is not None:
        if not args.within.strip():
            parser.error("--within needs an element name")
        options.extend(["--within", args.within])
    try:
        return run(args.program, args.states, options)
    except (OSError, ValueError, TypeError, subprocess.SubprocessError) as exc:
        print(f"check_native: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
