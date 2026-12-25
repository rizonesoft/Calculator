#!/usr/bin/env python3
"""Run Calculator's real isolated Windows clipboard contention tests inside private_station.py.

Never run this script on the interactive window station. It refuses to start unless
IMPOSSIBLE_PRIVATE_STATION is set and the current process window station has WSF_VISIBLE clear.
"""
from __future__ import annotations

import ctypes
from ctypes import wintypes
import os
from pathlib import Path
import subprocess
import sys
import time

FAILED_STATION = 125
WSF_VISIBLE = 1
CF_UNICODETEXT = 13
GMEM_MOVEABLE = 0x0002
GMEM_ZEROINIT = 0x0040


def require_private_station() -> None:
    if os.name != "nt":
        print("clipboard_holder: Windows only", file=sys.stderr)
        sys.exit(FAILED_STATION)
    if not os.environ.get("IMPOSSIBLE_PRIVATE_STATION"):
        print("clipboard_holder: IMPOSSIBLE_PRIVATE_STATION is unset; refusing to touch clipboard", file=sys.stderr)
        sys.exit(FAILED_STATION)
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    user32.GetProcessWindowStation.argtypes = []
    user32.GetProcessWindowStation.restype = wintypes.HANDLE
    user32.GetUserObjectInformationW.argtypes = [
        wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD)
    ]
    user32.GetUserObjectInformationW.restype = wintypes.BOOL
    station = user32.GetProcessWindowStation()
    if not station:
        print("clipboard_holder: GetProcessWindowStation failed", file=sys.stderr)
        sys.exit(FAILED_STATION)
    flags = (wintypes.DWORD * 3)()
    needed = wintypes.DWORD(0)
    if not user32.GetUserObjectInformationW(station, 1, flags, ctypes.sizeof(flags), ctypes.byref(needed)):
        print("clipboard_holder: GetUserObjectInformationW failed", file=sys.stderr)
        sys.exit(FAILED_STATION)
    if flags[2] & WSF_VISIBLE:
        print("clipboard_holder: window station is visible (WSF_VISIBLE); refusing to touch clipboard", file=sys.stderr)
        sys.exit(FAILED_STATION)


class Clipboard:
    def __init__(self) -> None:
        self.user32 = ctypes.WinDLL("user32", use_last_error=True)
        self.kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

        self.user32.OpenClipboard.argtypes = [wintypes.HWND]
        self.user32.OpenClipboard.restype = wintypes.BOOL
        self.user32.CloseClipboard.argtypes = []
        self.user32.CloseClipboard.restype = wintypes.BOOL
        self.user32.EmptyClipboard.argtypes = []
        self.user32.EmptyClipboard.restype = wintypes.BOOL
        self.user32.SetClipboardData.argtypes = [wintypes.UINT, wintypes.HANDLE]
        self.user32.SetClipboardData.restype = wintypes.HANDLE
        self.user32.RegisterClipboardFormatW.argtypes = [wintypes.LPCWSTR]
        self.user32.RegisterClipboardFormatW.restype = wintypes.UINT

        self.kernel32.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
        self.kernel32.GlobalAlloc.restype = wintypes.HGLOBAL
        self.kernel32.GlobalLock.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalLock.restype = ctypes.c_void_p
        self.kernel32.GlobalUnlock.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalUnlock.restype = wintypes.BOOL
        self.kernel32.GlobalFree.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalFree.restype = wintypes.HGLOBAL

    def open(self, timeout_s: float = 5.0) -> None:
        deadline = time.monotonic() + timeout_s
        while not self.user32.OpenClipboard(None):
            if time.monotonic() >= deadline:
                raise RuntimeError(f"OpenClipboard timed out (winerror={ctypes.get_last_error()})")
            time.sleep(0.01)

    def close(self) -> None:
        if not self.user32.CloseClipboard():
            raise RuntimeError(f"CloseClipboard failed (winerror={ctypes.get_last_error()})")

    def set_raw(self, fmt: int, payload: bytes) -> None:
        self.open()
        try:
            if not self.user32.EmptyClipboard():
                raise RuntimeError(f"EmptyClipboard failed (winerror={ctypes.get_last_error()})")
            handle = self.kernel32.GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, len(payload))
            if not handle:
                raise RuntimeError(f"GlobalAlloc failed (winerror={ctypes.get_last_error()})")
            ptr = self.kernel32.GlobalLock(handle)
            if not ptr:
                self.kernel32.GlobalFree(handle)
                raise RuntimeError(f"GlobalLock failed (winerror={ctypes.get_last_error()})")
            ctypes.memmove(ptr, payload, len(payload))
            self.kernel32.GlobalUnlock(handle)
            if not self.user32.SetClipboardData(fmt, handle):
                err = ctypes.get_last_error()
                self.kernel32.GlobalFree(handle)
                raise RuntimeError(f"SetClipboardData failed (winerror={err})")
        finally:
            self.close()

    def set_text(self, text: str) -> None:
        self.set_raw(CF_UNICODETEXT, (text + "\0").encode("utf-16-le"))

    def clear(self) -> None:
        self.open()
        try:
            if not self.user32.EmptyClipboard():
                raise RuntimeError(f"EmptyClipboard failed (winerror={ctypes.get_last_error()})")
        finally:
            self.close()

    def set_non_text(self) -> None:
        fmt = self.user32.RegisterClipboardFormatW("ImpossibleCalcTestNonText")
        if not fmt:
            raise RuntimeError(f"RegisterClipboardFormatW failed (winerror={ctypes.get_last_error()})")
        self.set_raw(fmt, b"data")


def write_marker(sync_dir: Path, name: str) -> None:
    tmp = sync_dir / f".{name}.tmp"
    tmp.write_bytes(b"ok")
    os.replace(tmp, sync_dir / name)


def wait_for(sync_dir: Path, name: str, proc: subprocess.Popen, deadline: float) -> bool:
    target = sync_dir / name
    while not target.exists():
        if proc.poll() is not None:
            return False
        if time.monotonic() >= deadline:
            raise TimeoutError(f"timed out waiting for {name}")
        time.sleep(0.01)
    return True


def kill_tree(proc: subprocess.Popen) -> None:
    if proc.poll() is not None:
        return
    subprocess.run(
        ["taskkill", "/T", "/F", "/PID", str(proc.pid)],
        capture_output=True,
        creationflags=subprocess.CREATE_NO_WINDOW,
        check=False,
    )
    try:
        proc.wait(timeout=5)
    except subprocess.TimeoutExpired:
        proc.kill()


def hold_step(clip: Clipboard, sync_dir: Path, step: int, text: str | None, hold_s: float,
              proc: subprocess.Popen, deadline: float) -> bool:
    if not wait_for(sync_dir, f"req-{step}", proc, deadline):
        return False
    if text is not None:
        clip.set_text(text)
    clip.open()
    try:
        write_marker(sync_dir, f"ack-{step}")
        time.sleep(hold_s)
    finally:
        clip.close()
    write_marker(sync_dir, f"rel-{step}")
    return True


def main(argv: list[str]) -> int:
    require_private_station()
    if len(argv) != 3:
        print("usage: clipboard_holder.py <standard-tests.exe> <sync-dir>", file=sys.stderr)
        return 2
    exe = argv[1]
    sync_dir = Path(argv[2])
    sync_dir.mkdir(parents=True, exist_ok=True)
    clip = Clipboard()
    deadline = time.monotonic() + 40.0
    proc = subprocess.Popen(
        [exe, "--clipboard-isolated", str(sync_dir)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )
    try:
        steps = [
            (1, None, 1.05),
            (2, "42.25", 1.05),
            (3, "keep-me", 2.5),
            (4, "99", 2.5),
        ]
        for step, text, hold_s in steps:
            if not hold_step(clip, sync_dir, step, text, hold_s, proc, deadline):
                break
        else:
            if wait_for(sync_dir, "req-5", proc, deadline):
                clip.clear()
                write_marker(sync_dir, "ack-5")
                if wait_for(sync_dir, "req-6", proc, deadline):
                    clip.set_non_text()
                    write_marker(sync_dir, "ack-6")
        remaining = max(1.0, deadline - time.monotonic())
        out, _ = proc.communicate(timeout=remaining)
        if out:
            print(out, end="")
        return proc.returncode
    except Exception as exc:
        kill_tree(proc)
        print(f"clipboard_holder: {exc}", file=sys.stderr)
        return 1
    finally:
        kill_tree(proc)


if __name__ == "__main__":
    sys.exit(main(sys.argv))
