"""Exercise the actual frame comparator and rejection paths on isolated files."""
import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image

spec = importlib.util.spec_from_file_location("frames", Path(__file__).resolve().parents[1] / "tools/check_frames.py")
frames = importlib.util.module_from_spec(spec)
spec.loader.exec_module(frames)


class FrameTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)

    def test_pixels(self):
        reference = self.root / "reference.png"
        actual = self.root / "actual.png"
        image = Image.new("RGB", frames.SIZE)
        image.save(reference)
        with self.assertRaises(ValueError):
            frames.compare(reference, actual, self.root / "missing.png")
        with self.assertRaises(ValueError):
            frames.compare(reference, reference, self.root / "alias.png")
        image.save(actual)
        self.assertEqual(frames.compare(reference, actual, self.root / "equal.png"), 0)
        image.putpixel((319, 477), (0, 1, 0))
        image.save(actual)
        self.assertEqual(frames.compare(reference, actual, self.root / "different.png"), 1)
        with self.assertRaises(FileExistsError):
            frames.compare(reference, actual, self.root / "equal.png")
        Image.new("RGB", (319, 478)).save(actual)
        with self.assertRaises(ValueError):
            frames.compare(reference, actual, self.root / "wrong.png")

    def test_provenance(self):
        folder = frames.output_folder(self.root)
        identity = {"binary": "application", "candidate": "commit"}
        record = dict(identity, run=folder.name, frames={})
        for i, theme in enumerate(frames.THEMES):
            path = folder / f"standard-compact-{theme}.png"
            raw = folder / theme / "standard.bgra"
            raw.parent.mkdir()
            image = Image.new("RGB", frames.SIZE, (i, i, i))
            image.save(path)
            raw.write_bytes(image.tobytes("raw", "BGRX"))
            record["frames"][theme] = dict(run=folder.name, theme=theme, actual=path.name,
                                            sha256=frames.digest(path), raw=frames.digest(raw))
        frames.verify(record, identity, folder)
        for field in identity:
            with patch.dict(record, {field: "stale"}), self.assertRaises(ValueError):
                frames.verify(record, identity, folder)
        for field in ("theme", "run", "sha256", "actual", "raw"):
            with patch.dict(record["frames"]["dark"], {field: "light"}), self.assertRaises(ValueError):
                frames.verify(record, identity, folder)
        del record["frames"]["light"]
        with self.assertRaises(ValueError):
            frames.verify(record, identity, folder)

    def test_interruption_and_retry(self):
        for exe in ("Calculator.exe", "standard-tests.exe"):
            (self.root / exe).touch()
        for error in (OSError("full disk"), InterruptedError(), PermissionError()):
            with patch.object(frames, "launch", side_effect=error), self.assertRaises(OSError):
                frames.run(self.root, self.root)
        self.assertFalse(list(self.root.rglob("manifest.json")))
        self.assertEqual(sum(p.is_dir() for p in self.root.glob("standard-*")), 3)
