"""Capture Calculator in isolated directories, then run the approved comparison."""
import argparse
import functools
import hashlib
import io
import json
import os
import signal
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "design"))
import check_design as design

TIMEOUT = 30
# WSL can take many seconds to start a Windows program on a busy machine. That is never the program's own time.
STARTUP = 30


def windows_path(path):
    if os.name == "nt":
        return str(path)
    return subprocess.check_output(["wslpath", "-w", str(path)], text=True, timeout=STARTUP).strip()


@functools.cache
def sdk_tools():
    if sdk := os.getenv("IMPOSSIBLE_SDK_DIR"):
        return Path(sdk) / "tools"
    # Standalone checks use the same pinned tree as app_build.
    repo = Path(os.getenv("IMPOSSIBLE_SDK_REPO", ROOT.parent / "SDK"))
    sys.path.insert(0, str(repo / "tools"))
    try:
        import app_build
        return app_build.sdk_at(app_build.pinned(ROOT), sdk=repo) / "tools"
    finally:
        sys.path.pop(0)


def launch(command, windows, timeout):
    if not windows:
        status = launch_once(command, False, timeout)
    else:
        python = sys.executable if os.name == "nt" else os.environ.get("WINDOWS_PYTHON", "python.exe")
        with tempfile.TemporaryDirectory() as temp:
            started = Path(temp) / "started"
            command = [python, "-I", "-B", windows_path(ROOT / "tools/windows_capture.py"), str(timeout),
                       windows_path(started), windows_path(sdk_tools()), *command]
            status = launch_once(command, True, timeout)
            # WSL also exits 1 when its link to Windows times out. Nothing ran, so nothing failed: start it again once.
            if status and os.name != "nt" and not started.exists():
                print(f"Windows never started the program (exit {status}), starting it again", flush=True)
                status = launch_once(command, True, timeout)
                if status and not started.exists():
                    raise OSError(f"Windows never started the program, exit {status}")
    if status == 124:
        raise TimeoutError(f"timed out after {timeout} seconds")
    if status:
        raise ValueError(f"capture exited {status}")


def launch_once(command, windows, timeout):
    process = subprocess.Popen(command, stdin=subprocess.PIPE, start_new_session=os.name != "nt")
    try:
        status = process.wait(timeout=timeout + (STARTUP if windows else 0))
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
    return status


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


def difference(folder, key, image=None, message=""):
    with Image.open(design.FRAMES / f"{key}.png") as ref:
        ref = ref.convert("RGB")
    if image is None:
        image = ref
    size = tuple(map(max, ref.size, image.size))
    box = (0, 0, *size)
    delta = ImageChops.difference(ref.crop(box), image.crop(box))
    if message:
        draw = ImageDraw.Draw(delta)
        draw.rectangle((0, 0, size[0]-1, size[1]-1), outline="red")
        import textwrap
        draw.multiline_text((6, 6), textwrap.fill(message[:500], width=max(12, size[0] // 7)), fill="white")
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
        if frame.convert("RGBA").getextrema()[3] != (255, 255):
            raise ValueError("nonopaque PNG")
        image = frame.convert("RGB")
    if list(image.size) != size:
        difference(folder, key, image)
        raise ValueError(f"image size {image.size}, expected {size}")
    try:
        entry = read_layout(out, state, size)
    except (OSError, TypeError, ValueError) as exc:
        difference(folder, key, image, str(exc))
        raise
    write(folder / f"{key}.png", data)
    return entry


def read_layout(out, state, size):
    layout = json.loads(read_output(out / "layout.json", 4 << 20))
    if not isinstance(layout, dict) or list(layout) != [state]:
        raise ValueError(f"expected one layout named {state}")
    entry = layout[state]
    if not isinstance(entry, dict) or entry.get("size") != size or not isinstance(entry.get("items"), list):
        raise ValueError(f"wrong layout or size, expected {size}")
    for item in entry["items"]:
        if not isinstance(item, dict) or not isinstance(item.get("name"), str) or not design.has_box(item):
            raise ValueError(f"malformed layout item {item!r}")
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


def executable_identity(program):
    if (any(p.is_symlink() or p.is_junction() for p in (program, *program.parents))
            or not program.is_file() or program.stat().st_nlink != 1):
        raise ValueError(f"missing or linked program {program}")
    return digest(program)


@functools.cache
def capture_temp():
    """SDK publication requires a local drive. WSL's own temp folder is a UNC path on Windows."""
    if os.name == "nt":
        return None
    python = os.environ.get("WINDOWS_PYTHON", "python.exe")
    ask = [python, "-I", "-c", "import tempfile; print(tempfile.gettempdir())"]
    try:
        path = subprocess.check_output(ask, text=True, timeout=STARTUP).strip()
    except subprocess.CalledProcessError:  # WSL's link to Windows timed out. The question changes nothing: ask again once.
        path = subprocess.check_output(ask, text=True, timeout=STARTUP).strip()
    return subprocess.check_output(["wslpath", "-u", path], text=True, timeout=STARTUP).strip()


def run(program, requested, restrictions, scratch=None, timeout=TIMEOUT):
    want = json.loads(design.LAYOUT.read_text(encoding="utf-8"))
    states = [design.slug(name) for name in requested] or list(want)
    if len(states) != len(set(states)) or not set(states) <= want.keys():
        raise ValueError(f"duplicate or unknown states: {states}")
    program = program.absolute()
    identity = executable_identity(program)
    if scratch is None and program.suffix.lower() == ".exe":
        scratch = capture_temp()
    folder = Path(tempfile.mkdtemp(prefix="calculator-native-", dir=scratch)).absolute()
    print(f"Candidate: {folder}", flush=True)
    windows = os.name == "nt" or program.suffix.lower() == ".exe"
    command = [windows_path(program)] if windows else [str(program)]
    if program.suffix.lower() == ".py":
        command.insert(0, sys.executable)

    def check_build():
        if executable_identity(program) != identity:
            raise ValueError("program changed during comparison")

    layouts = {}
    for state in states:
        pair = []
        for theme in design.THEMES:
            key = f"{state}-{theme}"
            invocation = folder / key
            invocation.mkdir()
            out = invocation / "pair"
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
            for theme in design.THEMES:
                difference(folder, f"{state}-{theme}", message=str(exc))
            raise ValueError(f"{state}: {exc}") from exc
    write(folder / "layout.json", json.dumps(layouts, allow_nan=False).encode())
    check_build()
    result = subprocess.run([sys.executable, str(design.HERE / "check_design.py"), "--candidate",
                             str(folder), "--states", *states, *restrictions], check=False, stdout=subprocess.PIPE,
                            encoding="utf-8", env={**os.environ, "PYTHONIOENCODING": "utf-8"})
    check_build()
    print(result.stdout, end="")
    if result.returncode:
        for state in states:
            for theme in design.THEMES:
                key = f"{state}-{theme}"
                layout_fault = next((line for line in result.stdout.splitlines() if line.startswith(f"{state}:")), "")
                if f"{key}:" in result.stdout or layout_fault:
                    with Image.open(folder / f"{key}.png") as image:
                        difference(folder, key, image.convert("RGB"), layout_fault)
        return 1
    return 0


def main():
    build = Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build" / ("windows" if os.name == "nt" else "linux")))
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("states", nargs="*")
    parser.add_argument("--program", type=Path, default=build / "Calculator-capture.exe")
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
    sys.stdout.reconfigure(encoding="utf-8")
    sys.exit(main())
