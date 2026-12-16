"""Launch the native Calculator in fresh capture directories and compare complete RGB frames."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import signal
import struct
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
SIZE = (320, 478)
THEMES = ("dark", "light")


def regular(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f"Expected regular file {path}")
    return path


def digest(path):
    return hashlib.sha256(regular(path).read_bytes()).hexdigest()


def launch(exe, cwd, *args):
    process = subprocess.Popen([exe, *args], cwd=cwd, start_new_session=os.name != "nt")
    try:
        status = process.wait(timeout=45)
    except BaseException:
        if os.name == "nt":
            subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True)
        else:
            os.killpg(process.pid, signal.SIGKILL)
        process.wait()
        raise
    if status:
        raise ValueError(f"{exe.name} exited {status} for {args}")


def frame(path):
    with Image.open(regular(path), formats=["PNG"]) as im:
        if im.size != SIZE or im.mode != "RGB" or im.n_frames != 1:
            raise ValueError(f"Expected RGB {SIZE}, got {im.mode} {im.size} in {path}")
        return im.copy()


def compare(reference, actual, difference):
    if os.path.samefile(regular(reference), regular(actual)):
        raise ValueError("Reference substituted for capture")
    delta = ImageChops.difference(frame(reference), frame(actual))
    count = sum(any(pixel) for pixel in struct.iter_unpack("BBB", delta.tobytes()))
    with difference.open("xb") as stream:
        delta.save(stream, "PNG")
    return count


def output_folder(path):
    path = Path(os.path.abspath(path))
    for directory in (*reversed(path.parents), path):
        if directory.is_symlink() or getattr(directory, "is_junction", lambda: False)():
            raise ValueError(f"Linked directory {directory}")
    if path.is_relative_to(ROOT / "design"):
        raise ValueError("Output must be outside design")
    path.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(prefix="standard-", dir=path))


def verify(record, expected, folder):
    for key, value in expected.items():
        if record.get(key) != value:
            raise ValueError(f"Incorrect {key}")
    if record.get("run") != folder.name or set(record.get("frames", {})) != set(THEMES):
        raise ValueError("Incomplete or mixed capture run")
    for theme in THEMES:
        item = record["frames"][theme]
        name = f"standard-compact-{theme}.png"
        actual = folder / name
        if (item["run"] != folder.name or item["theme"] != theme or item["actual"] != name
                or item["sha256"] != digest(actual) or item["raw"] != digest(folder / theme / "standard.bgra")):
            raise ValueError(f"Invalid {theme} capture identity")
        pixels = regular(folder / theme / "standard.bgra").read_bytes()
        if frame(actual).tobytes() != Image.frombytes("RGB", SIZE, pixels, "raw", "BGRX").tobytes():
            raise ValueError("Capture does not match the native buffer")


def run(actual, build):
    folder = output_folder(actual)
    print(f"Capture directory {folder}", flush=True)
    exe = regular(build / "Calculator.exe")
    candidate = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    expected = {"candidate": candidate, "binary": digest(exe), "mode": "standard", "state": "compact", "dpi": 96}
    record = dict(expected, run=folder.name, frames={})
    launch(regular(build / "standard-tests.exe"), folder)
    launch(exe, folder, "--one-frame")
    for theme in THEMES:
        sub = folder / theme
        sub.mkdir()
        launch(exe, sub, "--capture-standard", *(["--light"] if theme == "light" else []))
        width, height, dpi = struct.unpack("<iii", regular(sub / "dimensions.bin").read_bytes())
        if not (0 < width <= 4096 and 0 < height <= 4096 and 0 < dpi <= 960):
            raise ValueError("Invalid dimensions")
        raw = regular(sub / "standard.bgra")
        if raw.stat().st_size != width * height * 4:
            raise ValueError("Incomplete native frame")
        photo = Image.frombytes("RGB", (width, height), raw.read_bytes(), "raw", "BGRX")
        name = f"standard-compact-{theme}.png"
        dest = folder / name
        with dest.open("xb") as stream:
            photo.save(stream, "PNG")
        print(f"{name} {width}x{height} at {dpi} DPI")
        if dpi != 96:
            debug = regular(sub / "renderer96.bgra")
            if debug.stat().st_size != SIZE[0] * SIZE[1] * 4:
                raise ValueError("Incomplete offscreen diagnostic")
            probe = Image.frombytes("RGB", SIZE, debug.read_bytes(), "raw", "BGRX")
            with (sub / "offscreen.png").open("xb") as stream:
                probe.save(stream, "PNG")
            count = compare(ROOT / "design/frames" / name, sub / "offscreen.png", sub / "offscreen-diff.png")
            print(f"Separate 96 DPI native renderer diagnostic differs at {count} pixels")
        record["frames"][theme] = dict(actual=name, sha256=digest(dest), raw=digest(raw), theme=theme,
                                       run=folder.name, dpi=dpi, size=[width, height])
    if any(f["dpi"] != 96 or tuple(f["size"]) != SIZE for f in record["frames"].values()):
        raise ValueError("Native capture requires a 96 DPI client at 320x478. No resampling performed.")
    verify(record, dict(expected, binary=digest(exe)), folder)
    for item in record["frames"].values():
        dest = folder / item["actual"]
        diff = folder / f"{dest.stem}-diff.png"
        count = compare(ROOT / "design" / "frames" / dest.name, dest, diff)
        print(f"{dest.name} differs at {count} pixels")
        item.update(mismatches=count, difference=diff.name)
    with (folder / "manifest.tmp").open("x", encoding="utf-8") as stream:
        json.dump(record, stream, indent=2)
        stream.flush()
        os.fsync(stream.fileno())
    (folder / "manifest.tmp").rename(folder / "manifest.json")
    return int(any(item["mismatches"] for item in record["frames"].values()))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", choices=["standard"], required=True)
    parser.add_argument("--actual", required=True, type=Path)
    parser.add_argument("--build", type=Path, default=Path(os.getenv("IMPOSSIBLE_BUILD", ROOT / "build/linux")))
    args = parser.parse_args()
    try:
        sys.exit(run(args.actual, args.build.absolute()))
    except (ValueError, OSError, subprocess.SubprocessError, struct.error) as error:
        sys.exit(f"Native frame check failed: {error}")
