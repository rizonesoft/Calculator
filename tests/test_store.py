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


def build_faults(build, scratch):
    # Reuse the app build's pinned toolchain in a separate, disposable test tree.
    cache = {line.split(":", 1)[0]: line.split("=", 1)[1]
             for line in (build / "CMakeCache.txt").read_text().splitlines()
             if "=" in line and not line.startswith(("#", "/"))}
    cmake = cache["CMAKE_COMMAND"]
    keys = ("CMAKE_TOOLCHAIN_FILE", "CMAKE_MAKE_PROGRAM", "IMPOSSIBLE_LLVM", "IMPOSSIBLE_LLVM_RUNTIMES",
            "IMPOSSIBLE_SDK_DIR", "Python3_EXECUTABLE", "CMAKE_BUILD_TYPE")
    subprocess.check_call([cmake, "-S", Path(__file__).resolve().parents[1], "-B", scratch, "-G", "Ninja",
                           "-DCALCULATOR_FILE_FAULTS=ON", *(f"-D{k}={cache[k]}" for k in keys)])
    subprocess.check_call([cmake, "--build", scratch, "--target", "store-faults", "capture-faults"])
    return Path(scratch) / "store-faults.exe"


class Storage(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt" or "microsoft" in platform.release().lower(), "Windows host")
    def test_transactions(self):
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
        from check_native import launch, windows_path
        python = sys.executable if os.name == "nt" else os.getenv("WINDOWS_PYTHON", "python.exe")
        build = Path(os.environ["IMPOSSIBLE_BUILD"])
        command = [python, "-I", windows_path(Path(__file__).resolve()), windows_path(build / "store-tests.exe")]
        with tempfile.TemporaryDirectory() as scratch:
            # prove.py runs Windows Python on a copy of the Linux build without the build toolchain.
            if os.name != "nt" or build.name != "linux":
                command.append(windows_path(build_faults(build, scratch)))
            launch(command, True, 180)


@contextlib.contextmanager
def waiting(exe, path, value):
    with subprocess.Popen([exe, value, path], stdin=subprocess.PIPE, stdout=subprocess.PIPE) as process:
        try:
            line = process.stdout.readline().strip()
            assert line == b"ready", (value, line, process.poll())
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


def capture_faults(exe, root):
    import _winapi  # only Windows has it, and only Windows comes here
    out = root / "capture output"
    args = ["--design-state", "standard", "--theme", "dark", "--out", out]
    reference = None
    for option in ("--fail-png", "--fail-layout", "--abandon", "--fail-icon"):
        assert subprocess.call([exe, option, *args]) == 42, option
        assert not list(root.glob("capture output*")), option
        subprocess.check_call([exe, *args])
        pair = {file.name: file.read_bytes() for file in out.iterdir()}
        assert set(pair) == {"standard-dark.png", "layout.json"} and all(pair.values())
        if reference is not None:
            assert pair == reference
        reference = pair
        for file in out.iterdir():
            file.unlink()
        out.rmdir()
    for option in ("--short-png", "--short-layout"):
        subprocess.check_call([exe, option, *args])
        assert {file.name: file.read_bytes() for file in out.iterdir()} == reference
        for file in out.iterdir():
            file.unlink()
        out.rmdir()
    out.mkdir()
    scaled = [*args[:-2], "--scale", "150", *args[-2:]]
    lock = out / "standard-dark.png.lock"  # empty, and all that ever stays beside a picture
    picture = out / "standard-dark.png"
    subprocess.check_call([exe, *scaled])
    whole = picture.read_bytes()
    for option, left in (("--full", [".lock"]), ("--refused", [".lock"]), ("--cut-off", [".lock", ".part"])):
        picture.unlink()
        assert subprocess.call([exe, option, *scaled]) == 42, option
        assert sorted(file.suffix for file in out.iterdir()) == left and not lock.read_bytes(), option
        subprocess.check_call([exe, *scaled])  # the very next run is whole, and takes away what was left
        assert set(out.iterdir()) == {picture, lock} and picture.read_bytes() == whole, option
    assert subprocess.call([exe, *scaled]) == 2 and picture.read_bytes() == whole  # never written over
    picture.unlink()
    assert subprocess.call([exe, "--swap", *scaled]) == 42
    assert set(out.iterdir()) == {picture, lock} and picture.read_bytes() == whole
    picture.unlink()
    with lock.open("wb") as other:  # another program has the lock
        assert subprocess.call([exe, *scaled]) == 2 and list(out.iterdir()) == [lock]
        other.write(b"somebody else")
    subprocess.check_call([exe, *scaled])  # and lets go
    assert picture.read_bytes() == whole and lock.read_bytes() == b"somebody else"
    assert subprocess.call([exe, *scaled]) == 2 and lock.read_bytes() == b"somebody else"
    picture.unlink()
    lock.unlink()
    drive = [*scaled[:-1], str(out)[:2]]
    assert subprocess.call([exe, *drive], cwd=out) == 2 and not list(out.iterdir())
    away = root / "a link"
    _winapi.CreateJunction(str(out), str(away))
    assert subprocess.call([exe, *scaled[:-1], away]) == 2 and not list(out.iterdir())
    inside = out / "inside"
    inside.mkdir()
    assert subprocess.call([exe, *scaled[:-1], away / "inside"]) == 2 and not list(inside.iterdir())
    inside.rmdir()
    away.rmdir()  # the link alone
    out.rmdir()
    assert subprocess.call([exe, "--compete", *args]) == 42
    assert list(root.glob("capture output*")) == [out]
    assert subprocess.call([exe, "--fail-icon", *args]) == 42
    assert subprocess.call([exe, *args[:-1], out / "unavailable"]) == 2
    assert out.read_bytes() == b"foreign"


def exercise(exe, root, faults):
    os.environ["LOCALAPPDATA"] = str(root)
    path = root / "Calculator" / "state.bin"
    assert not path.parent.exists()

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

    other = root / "second profile"
    other.mkdir()
    alternate = other / "Calculator" / "state.bin"
    env = dict(os.environ, LOCALAPPDATA=str(other))
    subprocess.run([exe, "--three", alternate], cwd=other, env=env, input=b"x", capture_output=True, check=True)
    assert alternate.read_bytes() == old and path.read_bytes() == new
    assert subprocess.check_output([exe, "--load", path], cwd=other) == b"7"

    if faults:
        for option in ("--write", "--zero", "--disk-full", "--flush", "--replace", "--abandon",
                       "--short", "--collision", "--oom"):
            path.write_bytes(new)
            with waiting(faults, path, option) as writer:
                assert path.read_bytes() == (old if option in ("--short", "--collision") else new), option
                parts = list(path.parent.glob("state.bin.imtx-*.part"))
                assert len(parts) == int(option == "--abandon"), option
                release(writer)
                assert writer.wait() == 0 and path.read_bytes() == old, option
                assert not list(path.parent.glob("state.bin.imtx-*.part"))
        for replacing in (False, True):
            for option in ("--created", "--written", "--flushed", "--published"):
                if replacing:
                    path.write_bytes(new)
                else:
                    path.unlink(missing_ok=True)
                published = option == "--published"
                with waiting(faults, path, option) as writer:
                    subprocess.run([exe, "--check-busy", path], check=True)
                    assert writer.poll() is None
                    writer.kill()
                    writer.wait()
                assert len(list(path.parent.glob("state.bin.imtx-*.part"))) == int(not published)
                if replacing or published:
                    assert path.read_bytes() == (old if published else new)
                    read(0, b"3" if published else b"7")
                else:
                    assert not path.exists()
                    read(1, b"0")
                assert not list(path.parent.glob("state.bin.imtx-*.part"))

        path.write_bytes(b"broken")
        with contextlib.ExitStack() as stack:
            held = stack.enter_context(path.open("rb"))
            writer = stack.enter_context(waiting(faults, path, "--move-memory"))
            held.close()
            release(writer)
            assert writer.wait() == 0
        assert path.read_bytes() == b"broken" and not list(path.parent.glob("state.bin.damaged*"))
        print("Nine SDK faults, both move allocations and eight in-transaction kills verified")

    abandoned = path.with_name("state.bin.imtx-12345678-0123456789abcdef-12345678.part")
    abandoned.write_bytes(b"partial")
    path.write_bytes(new)
    with abandoned.open("rb") as held:
        read(0, b"7")
        assert save(exe, path, "--three") == old and held.read() == b"partial"
    read(0, b"3")
    assert not abandoned.exists()

    damaged = path.with_name(path.name + ".damaged")
    path.write_bytes(b"broken")
    with path.open("rb") as held:
        read(16)
        assert held.read() == b"broken" and not damaged.exists()
    with waiting(exe, path, "--hold-lock") as owner:
        with (subprocess.Popen([exe, "--load", path], stdout=subprocess.PIPE) as a,
              subprocess.Popen([exe, "--load", path], stdout=subprocess.PIPE) as b):
            time.sleep(.1)
            assert a.poll() is None and b.poll() is None and path.read_bytes() == b"broken"
            owner.kill()
            owner.wait()
            assert a.communicate()[0] == b.communicate()[0] == b"0"
            assert sorted((a.returncode, b.returncode)) == [1, 2]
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
    with waiting(exe, path, "--three") as writer:
        path.write_bytes(b"late damage")
        release(writer)
        assert writer.wait() == 18 and path.read_bytes() == b"late damage"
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
        assert writer.wait() == 0 and path.read_bytes() == new

    # Hold an actual readable snapshot without sharing until startup has failed.
    import _winapi
    path.write_bytes(old)
    with contextlib.ExitStack() as stack:
        handle = _winapi.CreateFile(str(path), _winapi.GENERIC_READ, 0, 0, _winapi.OPEN_EXISTING, 0, 0)
        try:
            writer = stack.enter_context(waiting(exe, path, "--read-failure"))
        finally:
            _winapi.CloseHandle(handle)
        assert path.read_bytes() == old
        release(writer)
        assert writer.wait() == 0 and path.read_bytes() == new
    read(0, b"7")

    for first, last in (("--three", "--seven"), ("--seven", "--three")):
        with waiting(exe, path, last) as older, waiting(exe, path, first) as newer:
            release(newer)
            assert newer.wait() == 0 and path.read_bytes() == (new if first == "--seven" else old)
            release(older)
            assert older.wait() == 0 and path.read_bytes() == (new if last == "--seven" else old)

        with waiting(exe, path, first) as a, waiting(exe, path, last) as b:
            release(a)
            release(b)
            assert a.wait() == b.wait() == 0 and path.read_bytes() in (old, new)

        with waiting(exe, path, "--three") as a, waiting(exe, path, "--seven") as b:
            victim, survivor = (a, b) if first == "--three" else (b, a)
            victim.kill()
            victim.wait()
            release(survivor)
            assert survivor.wait() == 0 and path.read_bytes() == (new if survivor is b else old)

    # Use a large, valid compatible extension to make the actual disk interval observable.
    def extend(snapshot):
        extra = b"X\0\0\0" + (131072).to_bytes(4, "little") + bytes(range(256)) * 512
        body = snapshot[16:] + extra
        return (snapshot[:8] + (len(body) + 16).to_bytes(4, "little")
                + zlib.crc32(body).to_bytes(4, "little") + body)

    save_reference = old
    old, new = extend(old), extend(new)
    path.write_bytes(save_reference)
    with waiting(exe, path, "--seven") as writer:
        path.write_bytes(old)
        release(writer)
        assert writer.wait() == 0 and path.read_bytes() == new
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
    unrelated = path.with_name("state.bin.imtx-keep.part")
    unrelated.write_bytes(b"keep")
    read(0, b"7" if actual == new else b"3")
    assert list(path.parent.glob("state.bin.imtx-*.part")) == [unrelated]
    assert unrelated.read_bytes() == b"keep"
    print(f"200 whole snapshots, {interrupted} interrupted saves, both outcomes observed")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        faults = shutil.copyfile(sys.argv[2], root / "store-faults.exe") if len(sys.argv) > 2 else None
        if faults:
            capture_faults(shutil.copyfile(Path(sys.argv[2]).with_name("capture-faults.exe"),
                                          root / "capture-faults.exe"), root)
        exercise(shutil.copyfile(sys.argv[1], root / "store-tests.exe"), root, faults)
