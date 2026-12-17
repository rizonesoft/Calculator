"""Run the actual SDK file transactions and crash tests in a bounded Windows job."""
import contextlib
import os
import platform
import random
import shutil
import stat
import subprocess
import sys
import tempfile
import time
import unittest
import zlib
from pathlib import Path


class Storage(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt" or "microsoft" in platform.release().lower(), "Windows host")
    def test_transactions(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
        from check_native import launch, windows_path
        python = sys.executable if os.name == "nt" else os.getenv("WINDOWS_PYTHON", "python.exe")
        launch([python, "-I", windows_path(Path(__file__).resolve()),
                windows_path(Path(os.environ["IMPOSSIBLE_BUILD"]) / "store-tests.exe")], True, 180)


@contextlib.contextmanager
def waiting(exe, path, value):
    with subprocess.Popen([exe, value, path], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        try:
            assert process.stdout.readline().strip() == b"ready"
            yield process
        finally:
            if process.poll() is None:
                # The console fixture launches no children. Its whole job is also owned by windows_capture.
                process.kill()
            process.wait()


def release(process, hold=False):
    process.stdin.write(b"k" if hold else b"x")
    process.stdin.close()


def save(exe, path, value):
    with waiting(exe, path, value) as process:
        release(process)
        assert process.wait() == 0
    return path.read_bytes()


def exercise(exe, root):
    path = root / "Calculator data" / "state.bin"
    path.parent.mkdir()

    def read(status, shown=b""):
        child = subprocess.run([exe, "--load", path], capture_output=True)
        assert (child.returncode, child.stdout) == (status, shown), (status, child.returncode, child.stdout)

    read(1, b"0")
    old = save(exe, path, "--three")
    read(0, b"3")
    new = save(exe, path, "--seven")
    assert old != new
    read(0, b"7")
    assert subprocess.call([exe, "--fail-memory", path]) == 0 and path.read_bytes() == new

    damaged = path.with_name(path.name + ".damaged")
    path.write_bytes(b"broken")
    with path.open("rb") as held:
        read(16)
        assert held.read() == b"broken" and not damaged.exists()
    read(2, b"0")
    assert damaged.read_bytes() == b"broken" and not path.exists()
    read(1, b"0")
    path.write_bytes(b"other")
    read(2, b"0")
    assert damaged.read_bytes() == b"broken"
    assert [p.read_bytes() for p in root.rglob("state.bin.damaged.*")] == [b"other"]

    future = new[:4] + (2).to_bytes(4, "little") + new[8:]
    path.write_bytes(future)
    read(14)
    assert path.read_bytes() == future
    path.write_bytes(new)
    with waiting(exe, path, "--three") as writer:
        path.write_bytes(future)
        release(writer)
        assert writer.wait() == 14 and path.read_bytes() == future

    path.write_bytes(new)
    path.chmod(stat.S_IREAD)
    try:
        with waiting(exe, path, "--three") as writer:
            release(writer)
            assert writer.wait() == 17 and path.read_bytes() == new
    finally:
        path.chmod(stat.S_IWRITE)
    assert save(exe, path, "--three") == old
    path.unlink()
    path.mkdir()
    with waiting(exe, path, "--read-failure") as writer:
        path.rmdir()
        path.write_bytes(old)
        release(writer)
        assert writer.wait() == 18 and path.read_bytes() == old

    for first, last in (("--three", "--seven"), ("--seven", "--three")):
        with waiting(exe, path, last) as older, waiting(exe, path, first) as newer:
            release(newer)
            assert newer.wait() == 0 and path.read_bytes() == (new if first == "--seven" else old)
            release(older)
            assert older.wait() == 0 and path.read_bytes() == (new if last == "--seven" else old)

    # Use a large, valid compatible extension to make the actual disk interval observable.
    def extend(snapshot):
        extra = b"X\0\0\0" + (131072).to_bytes(4, "little") + bytes(range(256)) * 512
        body = snapshot[16:] + extra
        return (snapshot[:8] + (len(body) + 16).to_bytes(4, "little")
                + zlib.crc32(body).to_bytes(4, "little") + body)

    save_reference = old
    old, new = extend(old), extend(new)
    path.write_bytes(old)
    assert save(exe, path, "--seven") == new
    rng = random.Random(42)
    # Kill before the save, and immediately after publication, as well as during the random trials.
    for after in (False, True):
        path.write_bytes(old)
        with waiting(exe, path, "--seven") as writer:
            if after:
                release(writer, hold=True)
                assert writer.stdout.readline().strip() == b"saved"
            writer.kill()
            writer.wait()
        assert path.read_bytes() == (new if after else old)

    # Interrupted first publication leaves either no file or one complete snapshot.
    for after in (False, True):
        path.unlink(missing_ok=True)
        with waiting(exe, path, "--three") as writer:
            if after:
                release(writer, hold=True)
                assert writer.stdout.readline().strip() == b"saved"
            writer.kill()
            writer.wait()
        if after:
            assert path.read_bytes() == save_reference
        else:
            assert not path.exists()

    outcomes = set()
    interrupted = 0
    for i in range(200):
        start, end, option = (old, new, "--seven") if i % 2 else (new, old, "--three")
        path.write_bytes(start)
        with waiting(exe, path, option) as writer:
            release(writer, hold=True)
            until = time.perf_counter() + rng.random() ** 2 * .035
            while time.perf_counter() < until:
                if writer.poll() is not None:
                    break
            assert writer.poll() is None
            writer.kill()
            interrupted += 1
            writer.wait()
        actual = path.read_bytes()
        assert actual in (start, end)
        outcomes.add(actual == end)
    assert interrupted == 200 and outcomes == {False, True}, (interrupted, outcomes)
    print(f"200 whole snapshots, {interrupted} interrupted saves, both outcomes observed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        exercise(shutil.copyfile(sys.argv[1], root / "store-tests.exe"), root)
