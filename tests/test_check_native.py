"""End-to-end contract tests. Only the capture producer is a stand-in."""
import contextlib
import io
import json
import os
import platform
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from PIL import Image, ImageChops

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import check_native as native

DESIGN = ROOT / "design"
LAYOUT = json.loads((DESIGN / "layout.json").read_text(encoding="utf-8"))
FAKE = r'''
import json, os, sys, time
from pathlib import Path
assert sys.argv[1::2] == ["--design-state", "--theme", "--out"]
_, state, _, theme, _, folder = sys.argv[1:]
out = Path(folder)
assert not out.exists() and not list(out.parent.iterdir())
out.mkdir()
key = state + "-" + theme
home = Path(__file__).parent
with (home / "calls").open("a", encoding="utf-8") as log:
    print(key, folder, file=log)
fault = (home / "fault").read_text()
if fault == "sleep":
    time.sleep(5)
if fault == "exit":
    sys.exit(4)
if fault == "missing":
    sys.exit()
if fault == "change":
    with open(__file__, "a") as f:
        f.write("\n")
source = Path(DESIGN)
frame = out / (key + ".png")
original = source / "frames" / frame.name
layout = json.loads((source / "layout.json").read_text(encoding="utf-8"))[state]
if fault == "collision":
    (out.parent.parent / frame.name).write_bytes(b"prior")
if fault == "link":
    frame.symlink_to(original)
elif fault == "oversize":
    with frame.open("wb") as f:
        f.truncate(17 << 20)
elif fault == "broken":
    frame.write_bytes(original.read_bytes()[:-12])
elif fault == "plant" and theme == "dark":
    frame.write_bytes((home / "changed.png").read_bytes())
else:
    frame.write_bytes(original.read_bytes())
if fault == "symbol":
    layout["items"] = [i for i in layout["items"] if i["name"] != "√x"]
if fault == "move":
    layout["items"][1]["box"][0] += 1
if fault == "layout-size":
    layout["size"][1] += 1
if fault == "mixed" and theme == "light":
    layout["items"].pop()
if fault == "single":
    for item in layout["items"]:
        for prop in ("ink", "fill"):
            item[prop] = item[prop][theme == "light"]
(out / "layout.json").write_text("{" if fault == "json" else json.dumps({state: layout}))
'''


class Native(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.home = Path(temp.name)
        self.program = self.home / "fake.py"
        self.program.write_text("DESIGN = " + repr(str(DESIGN)) + "\n" + FAKE, encoding="utf-8")
        self.source = DESIGN / "frames/standard-dark.png"
        def references():
            return {path: native.digest(path) for path in [DESIGN / "layout.json", *(DESIGN / "frames").glob("*.png")]}
        before = references()
        self.addCleanup(lambda: self.assertEqual(references(), before))

    def check(self, fault="", states=("Standard",), options=(), ok=False, timeout=30):
        (self.home / "fault").write_text(fault)
        log = io.StringIO()
        with contextlib.redirect_stdout(log):
            try:
                status = native.run(self.program, states, list(options), self.home, timeout)
            except (ValueError, OSError) as error:
                print(error)
                status = 1
        self.assertEqual(status, int(not ok), log.getvalue())
        return log.getvalue()

    def test_all_and_selected(self):
        self.assertIn(f"{len(LAYOUT) * 2} frames", self.check(states=[], ok=True))
        self.check("single", ("History Pane", "Standard"), ok=True)
        calls = [line.split(" ", 1) for line in (self.home / "calls").read_text(encoding="utf-8").splitlines()]
        self.assertEqual([key for key, _ in calls],
                         [s + "-" + t for s in [*LAYOUT, "history-pane", "standard"] for t in ("dark", "light")])
        self.assertEqual(len({path for _, path in calls}), len(calls))

    def test_preflight(self):
        for states in (["wrong"], ["standard", "Standard"]):
            self.assertIn("unknown", self.check(states=states))
        self.assertFalse((self.home / "calls").exists())
        if os.name != "nt":
            linked = self.home / "dir"
            linked.symlink_to(self.home, target_is_directory=True)
            with self.assertRaisesRegex(ValueError, "linked"):
                native.run(linked / "fake.py", [], [])
            alias = self.home / "alias.py"
            alias.hardlink_to(self.program)
            with self.assertRaisesRegex(ValueError, "linked"):
                native.run(alias, [], [])
        self.program.unlink()
        self.assertIn("missing", self.check())

    def test_restore_reports_both_launcher_failures(self):
        import check_caption_restore as restore
        with mock.patch.object(restore, 'windows_path', side_effect=[subprocess.CalledProcessError(1, 'wslpath'),
                                                                  FileNotFoundError('launcher')]):
            errors = restore.walk()
        self.assertEqual([e.split(':')[0] for e in errors], ['--minimum', '--resized'])

    @unittest.skipIf(os.name == "nt", "WSL starts Windows programs")
    def test_a_program_that_never_started_is_started_again(self):
        # Stands in for WSL's launcher: arguments are python flags, helper, timeout, started marker, SDK, command.
        fake = self.home / "launcher"
        fake.write_text("""#!/bin/sh
echo run >> "$0.runs"
case $(cat "$0.mode") in
slow) sleep 1; touch "$5"; exit 0;;
once) [ $(wc -l < "$0.runs") = 1 ] && exit 1; touch "$5"; exit 0;;
never) exit 1;;
failed) touch "$5"; exit 1;;
esac
""")
        fake.chmod(0o755)
        runs = Path(f"{fake}.runs")
        with mock.patch.dict(os.environ, WINDOWS_PYTHON=str(fake)), mock.patch.object(native, "windows_path", str):
            for mode, count, error in (("slow", 1, None), ("once", 2, None), ("never", 2, OSError),
                                       ("failed", 1, ValueError)):
                with self.subTest(mode=mode):
                    Path(f"{fake}.mode").write_text(mode)
                    runs.unlink(missing_ok=True)
                    # Five seconds of start-up would leave "slow" half a second and stop it. Start-up has its own allowance.
                    limit = -4.5 if mode == "slow" else 5
                    if error:
                        with self.assertRaises(error):
                            native.launch(["program"], True, limit)
                    else:
                        native.launch(["program"], True, limit)
                    self.assertEqual(len(runs.read_text().splitlines()), count)

    @unittest.skipIf(os.name == "nt", "WSL starts Windows programs")
    def test_the_windows_temp_folder_is_asked_for_again(self):
        lost = subprocess.CalledProcessError(1, "python.exe")
        ask = native.capture_temp.__wrapped__
        with mock.patch.object(subprocess, "check_output", side_effect=[lost, "C:\\Temp\n", "/mnt/c/Temp\n"]):
            self.assertEqual(ask(), "/mnt/c/Temp")
        with mock.patch.object(subprocess, "check_output", side_effect=[lost, lost]) as run:
            with self.assertRaises(subprocess.CalledProcessError):
                ask()
            self.assertEqual(run.call_count, 2)

    def test_launch_failure(self):
        # A real file passes preflight, then the OS refuses to execute it.
        producer = self.program
        self.program = self.home / "not-executable"
        self.program.write_bytes(b"invalid executable")
        log = self.check()
        self.assertIn("standard-dark", log)
        self.assertFalse((self.home / "calls").exists())
        failed, = self.home.glob("calculator-native-*")
        self.assertTrue((failed / "standard-dark").is_dir())
        self.assertFalse((failed / "layout.json").exists())
        self.program = producer
        self.check(ok=True)
        self.assertEqual(len(list(self.home.glob("calculator-native-*"))), 2)
        self.assertEqual(list((failed / "standard-dark").iterdir()), [])
        self.assertFalse((failed / "layout.json").exists())

    def test_bad_producer(self):
        for fault in ("missing", "broken", "json", "mixed", "exit", "oversize", "change", "move"):
            with self.subTest(fault=fault):
                self.assertIn("standard", self.check(fault))
        self.assertIn("layout", self.check("layout-size", options=["--within", "win"]))
        self.assertIn("standard-dark", self.check("sleep", timeout=.3))
        self.check(ok=True)

    def diagnostic(self, output):
        path = next(line.split("difference: ")[1] for line in output.splitlines()
                    if line.startswith("standard-dark difference: "))
        with Image.open(path) as image:
            self.assertIsNotNone(image.getbbox())
            return image.copy()

    def test_unicode_diagnostic(self):
        with mock.patch.dict(os.environ, {"PYTHONIOENCODING": "cp1252"}):
            self.assertIn("√x", self.check("symbol"))

    def test_geometry(self):
        for fault in ("move", "layout-size", "mixed"):
            with self.subTest(fault=fault):
                picture = self.diagnostic(self.check(fault))
                self.assertEqual(picture.size, (320, 481))
                self.assertEqual(picture.getpixel((0, 0)), (255, 0, 0))

    def test_faults_and_diagnostics(self):
        with Image.open(self.source) as image:
            image = image.convert("RGB")
        path = self.home / "changed.png"
        image.save(path, transparency=image.getpixel((0, 0)))
        self.assertIn("nonopaque", self.check("plant"))
        image.crop((0, 0, 319, 481)).save(path)
        output = self.check("plant", options=["--below-title"])
        self.assertIn("image size", output)
        self.assertEqual(self.diagnostic(output).getpixel((319, 100)), image.getpixel((319, 100)))
        brighter = ImageChops.add(image, Image.new("RGB", image.size, (3, 3, 3)))
        brighter.save(path)
        output = self.check("plant")
        self.assertEqual(self.diagnostic(output).getpixel((2, 100)), (3, 3, 3))
        for rect, name, restriction in [((48, 8, 101, 24), "Calculator", ["--below-title"]),
                                        ((52, 40, 126, 64), "Standard", ["--within", "Calculator"])]:
            changed = image.copy()
            changed.paste(image.getpixel(rect[:2]), rect)
            changed.save(path)
            self.assertIn(name, self.check("plant"))
            self.check("plant", options=restriction, ok=True)
            self.assertIn("standard-dark", self.check("plant", options=["--within", name]))
        self.assertIn("standard-dark", self.check("plant", options=["--below-title"]))

    def test_refusal_and_retry(self):
        if os.name != "nt":
            self.assertIn("invalid", self.check("link"))
        self.assertIn("standard-dark", self.check("collision"))
        original = Path.open
        def failed_write(path, mode="r", *args, **kwargs):
            if mode == "xb" and path.name == "standard-light.png":
                with original(path, mode) as stream:
                    stream.write(b"partial")
                    raise failure
            return original(path, mode, *args, **kwargs)
        for failure in (PermissionError("busy"), OSError("disk full"), InterruptedError("interrupted")):
            with mock.patch.object(Path, "open", failed_write):
                self.assertIn(str(failure), self.check())
        def evidence():
            return {p: p.read_bytes() for p in self.home.glob("calculator-native-*/standard-*.png")}
        prior = evidence()
        self.assertEqual(list(prior.values()).count(b"partial"), 3)
        self.assertIn(b"prior", prior.values())
        self.check(ok=True)
        after = evidence()
        self.assertEqual(len(after), len(prior) + 2)
        for path, content in prior.items():
            self.assertEqual(after[path], content)

    @unittest.skipUnless(os.name == "nt" or "microsoft" in platform.release().lower(), "Windows job")
    def test_windows_job(self):
        python = sys.executable if os.name == "nt" else shutil.which(os.getenv("WINDOWS_PYTHON", "python.exe"))
        self.assertTrue(python)
        # Verify the actual desktop of the child, including when a visible run was requested upstream.
        probe = """import ctypes, os
u, k = ctypes.windll.user32, ctypes.windll.kernel32
u.GetThreadDesktop.restype = ctypes.c_void_p
desktop = ctypes.c_void_p(u.GetThreadDesktop(k.GetCurrentThreadId()))
name = ctypes.create_unicode_buffer(256)
size = ctypes.c_ulong()
assert u.GetUserObjectInformationW(desktop, 2, name, ctypes.sizeof(name), ctypes.byref(size))
assert name.value == os.environ.get("IMPOSSIBLE_PRIVATE_DESKTOP_NAME") and name.value.startswith("im-test-")
"""
        with mock.patch.dict(os.environ, IMPOSSIBLE_VISIBLE_DESKTOP="1"):
            native.launch([native.windows_path(Path(python)), "-I", "-c", probe], True, 5)
        child = self.home / "tree.py"
        child.write_text("""import os, subprocess, sys, time
from pathlib import Path
p = subprocess.Popen([sys.executable, '-c', 'import time; time.sleep(15)'])
Path(sys.argv[1]).write_text(str(os.getpid()) + ',' + str(p.pid))
if sys.argv[2] != 'early':
    time.sleep(15)
""")
        for mode in ("early", "timeout", "interrupt"):
            marker = self.home / mode
            command = [native.windows_path(Path(python)), native.windows_path(child),
                       native.windows_path(marker), mode]
            if mode == "early":
                native.launch(command, True, 5)
            elif mode == "timeout":
                with self.assertRaises(TimeoutError):
                    native.launch(command, True, 2)
            else:
                wait = subprocess.Popen.wait

                def interrupt(process, timeout=None, marker=marker, wait=wait):
                    if timeout == 5 + native.STARTUP:
                        import time
                        for _ in range(20 * native.STARTUP):
                            if marker.exists():
                                raise KeyboardInterrupt
                            time.sleep(.05)
                        self.fail("no process tree")
                    return wait(process, timeout)

                with mock.patch.object(subprocess.Popen, "wait", interrupt), self.assertRaises(KeyboardInterrupt):
                    native.launch(command, True, 5)
            pids = marker.read_text().split(",")
            self.assertEqual(len(pids), 2)
            subprocess.run([python, "-I", "-c", """import ctypes, sys
k = ctypes.windll.kernel32
for pid in sys.argv[1:]:
    h = k.OpenProcess(0x100000, False, int(pid))
    if h and k.WaitForSingleObject(h, 2000) != 0:
        sys.exit('process still running: ' + pid)
""", *pids], check=True, stdin=subprocess.DEVNULL, timeout=native.STARTUP)
