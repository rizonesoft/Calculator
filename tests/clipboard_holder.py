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
import threading
import time

FAILED_STATION = 125
WSF_VISIBLE = 1
CF_UNICODETEXT = 13
GMEM_MOVEABLE = 0x0002
GMEM_ZEROINIT = 0x0040
WM_DESTROYCLIPBOARD = 0x0307
WM_RENDERFORMAT = 0x0305
WM_APP = 0x8000
WM_QUIT = 0x0012
WM_OWNER_SLOW_DESTROY = WM_APP + 1
WM_OWNER_DELAY_RENDER = WM_APP + 2
WM_OWNER_SLOW_DESTROY_ESC = WM_APP + 3
HWND_MESSAGE = wintypes.HWND(-3)
TREESCOPE_SUBTREE = 7


class GUID(ctypes.Structure):
    _fields_ = [
        ("Data1", wintypes.DWORD),
        ("Data2", wintypes.WORD),
        ("Data3", wintypes.WORD),
        ("Data4", ctypes.c_ubyte * 8),
    ]

    def __eq__(self, other: object) -> bool:
        return isinstance(other, GUID) and bytes(self) == bytes(other)


def _guid(d1: int, d2: int, d3: int, d4: tuple[int, ...]) -> GUID:
    return GUID(d1, d2, d3, (ctypes.c_ubyte * 8)(*d4))


IID_IUnknown = _guid(0x00000000, 0x0000, 0x0000, (0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46))
CLSID_CUIAutomation8 = _guid(0xE22AD333, 0xB25F, 0x460C, (0x83, 0xD0, 0x05, 0x81, 0x10, 0x73, 0x95, 0xC9))
IID_IUIAutomation = _guid(0x30CBE57D, 0xD9D0, 0x452A, (0xAB, 0x13, 0x7A, 0xC5, 0xAC, 0x48, 0x25, 0xEE))
IID_IUIAutomation5 = _guid(0x25F700C8, 0xD816, 0x4057, (0xA9, 0xDC, 0x3C, 0xBD, 0xEE, 0x77, 0xE2, 0x56))
IID_IUIAutomationNotificationEventHandler = _guid(
    0xC7CB2637, 0xE6C2, 0x4D0C, (0x85, 0xDE, 0x49, 0x48, 0xC0, 0x21, 0x75, 0xC7)
)


class _OwnerWindow:
    """Background Win32 message-only clipboard owner for slow WM_DESTROYCLIPBOARD and delayed WM_RENDERFORMAT."""

    def __init__(self, sync_dir: Path) -> None:
        self.sync_dir = sync_dir
        self.user32 = ctypes.WinDLL("user32", use_last_error=True)
        self.kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
        self.ready = threading.Event()
        self.done_ev = threading.Event()
        self.error: str = ""
        self.hwnd: int = 0
        self.tid: int = 0
        self.slow_destroy_delay: float = 0.25
        self.slow_destroy_rel: str = "rel-8"
        self._wndproc = None
        self.thread = threading.Thread(target=self._run, daemon=True)
        self.thread.start()
        if not self.ready.wait(timeout=5.0) or not self.hwnd:
            raise RuntimeError("owner window failed to start")

    def _run(self) -> None:
        WNDPROC = ctypes.WINFUNCTYPE(ctypes.c_ssize_t, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)

        class WNDCLASSW(ctypes.Structure):
            _fields_ = [
                ("style", wintypes.UINT),
                ("lpfnWndProc", WNDPROC),
                ("cbClsExtra", ctypes.c_int),
                ("cbWndExtra", ctypes.c_int),
                ("hInstance", wintypes.HINSTANCE),
                ("hIcon", wintypes.HANDLE),
                ("hCursor", wintypes.HANDLE),
                ("hbrBackground", wintypes.HANDLE),
                ("lpszMenuName", wintypes.LPCWSTR),
                ("lpszClassName", wintypes.LPCWSTR),
            ]

        self.user32.DefWindowProcW.argtypes = [wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM]
        self.user32.DefWindowProcW.restype = ctypes.c_ssize_t
        self.user32.OpenClipboard.argtypes = [wintypes.HWND]
        self.user32.OpenClipboard.restype = wintypes.BOOL
        self.user32.EmptyClipboard.argtypes = []
        self.user32.EmptyClipboard.restype = wintypes.BOOL
        self.user32.CloseClipboard.argtypes = []
        self.user32.CloseClipboard.restype = wintypes.BOOL
        self.user32.SetClipboardData.argtypes = [wintypes.UINT, wintypes.HANDLE]
        self.user32.SetClipboardData.restype = wintypes.HANDLE
        self.kernel32.GlobalAlloc.argtypes = [wintypes.UINT, ctypes.c_size_t]
        self.kernel32.GlobalAlloc.restype = wintypes.HGLOBAL
        self.kernel32.GlobalLock.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalLock.restype = ctypes.c_void_p
        self.kernel32.GlobalUnlock.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalUnlock.restype = wintypes.BOOL
        self.kernel32.GlobalFree.argtypes = [wintypes.HGLOBAL]
        self.kernel32.GlobalFree.restype = wintypes.HGLOBAL

        def set_text_locked(text: str) -> None:
            payload = (text + "\0").encode("utf-16-le")
            h = self.kernel32.GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, len(payload))
            if not h:
                return
            p = self.kernel32.GlobalLock(h)
            if not p:
                self.kernel32.GlobalFree(h)
                return
            ctypes.memmove(p, payload, len(payload))
            self.kernel32.GlobalUnlock(h)
            if not self.user32.SetClipboardData(CF_UNICODETEXT, h):
                self.kernel32.GlobalFree(h)

        def wndproc(hwnd, msg, wp, lp):
            if msg in (WM_OWNER_SLOW_DESTROY, WM_OWNER_SLOW_DESTROY_ESC):
                is_esc = msg == WM_OWNER_SLOW_DESTROY_ESC
                self.slow_destroy_delay = 0.55 if is_esc else 0.25
                self.slow_destroy_rel = "rel-8b" if is_esc else "rel-8"
                seed_text = "old-slow-esc" if is_esc else "old-slow"
                try:
                    if not self.user32.OpenClipboard(hwnd):
                        raise RuntimeError(f"owner OpenClipboard failed (winerror={ctypes.get_last_error()})")
                    try:
                        if not self.user32.EmptyClipboard():
                            raise RuntimeError(f"owner EmptyClipboard failed (winerror={ctypes.get_last_error()})")
                        payload = (seed_text + "\0").encode("utf-16-le")
                        h = self.kernel32.GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, len(payload))
                        if not h:
                            raise RuntimeError(f"owner GlobalAlloc failed (winerror={ctypes.get_last_error()})")
                        p = self.kernel32.GlobalLock(h)
                        if not p:
                            self.kernel32.GlobalFree(h)
                            raise RuntimeError(f"owner GlobalLock failed (winerror={ctypes.get_last_error()})")
                        ctypes.memmove(p, payload, len(payload))
                        self.kernel32.GlobalUnlock(h)
                        if not self.user32.SetClipboardData(CF_UNICODETEXT, h):
                            err = ctypes.get_last_error()
                            self.kernel32.GlobalFree(h)
                            raise RuntimeError(f"owner SetClipboardData failed (winerror={err})")
                    finally:
                        if not self.user32.CloseClipboard():
                            raise RuntimeError(f"owner CloseClipboard failed (winerror={ctypes.get_last_error()})")
                except Exception as exc:
                    self.error = str(exc)
                self.done_ev.set()
                return 0
            if msg == WM_OWNER_DELAY_RENDER:
                try:
                    if not self.user32.OpenClipboard(hwnd):
                        raise RuntimeError(f"owner delay OpenClipboard failed (winerror={ctypes.get_last_error()})")
                    try:
                        if not self.user32.EmptyClipboard():
                            raise RuntimeError(f"owner delay EmptyClipboard failed (winerror={ctypes.get_last_error()})")
                        self.user32.SetClipboardData(CF_UNICODETEXT, None)
                    finally:
                        if not self.user32.CloseClipboard():
                            raise RuntimeError(f"owner delay CloseClipboard failed (winerror={ctypes.get_last_error()})")
                except Exception as exc:
                    self.error = str(exc)
                self.done_ev.set()
                return 0
            if msg == WM_DESTROYCLIPBOARD:
                time.sleep(self.slow_destroy_delay)
                write_marker(self.sync_dir, self.slow_destroy_rel)
                return 0
            if msg == WM_RENDERFORMAT and wp == CF_UNICODETEXT:
                time.sleep(1.8)
                set_text_locked("888")
                write_marker(self.sync_dir, "rel-9")
                return 0
            return self.user32.DefWindowProcW(hwnd, msg, wp, lp)

        self._wndproc = WNDPROC(wndproc)
        hinst = self.kernel32.GetModuleHandleW(None)
        cls_name = f"ImCalcOwnerTest_{os.getpid()}"
        wc = WNDCLASSW(lpfnWndProc=self._wndproc, hInstance=hinst, lpszClassName=cls_name)
        self.user32.RegisterClassW(ctypes.byref(wc))
        self.tid = self.kernel32.GetCurrentThreadId()
        self.hwnd = int(self.user32.CreateWindowExW(0, cls_name, "", 0, 0, 0, 0, 0, HWND_MESSAGE, None, hinst, None) or 0)
        self.ready.set()
        msg = wintypes.MSG()
        while self.user32.GetMessageW(ctypes.byref(msg), None, 0, 0) > 0:
            self.user32.TranslateMessage(ctypes.byref(msg))
            self.user32.DispatchMessageW(ctypes.byref(msg))
        if self.hwnd:
            self.user32.DestroyWindow(self.hwnd)

    def send(self, msg: int) -> None:
        self.error = ""
        self.done_ev.clear()
        self.user32.PostMessageW(wintypes.HWND(self.hwnd), msg, 0, 0)
        if not self.done_ev.wait(timeout=5.0):
            raise TimeoutError(f"owner window msg {msg} timed out")
        if self.error:
            raise RuntimeError(self.error)

    def close(self) -> None:
        if self.tid:
            self.user32.PostThreadMessageW(self.tid, WM_QUIT, 0, 0)
        self.thread.join(timeout=3.0)


def _find_pid_hwnd(pid: int, title: str, timeout_s: float) -> int:
    user32 = ctypes.WinDLL("user32", use_last_error=True)
    EnumProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    user32.EnumWindows.argtypes = [EnumProc, wintypes.LPARAM]
    user32.EnumWindows.restype = wintypes.BOOL
    user32.GetWindowThreadProcessId.argtypes = [wintypes.HWND, ctypes.POINTER(wintypes.DWORD)]
    user32.GetWindowThreadProcessId.restype = wintypes.DWORD
    user32.GetWindowTextW.argtypes = [wintypes.HWND, wintypes.LPWSTR, ctypes.c_int]
    user32.GetWindowTextW.restype = ctypes.c_int
    deadline = time.monotonic() + timeout_s
    while time.monotonic() < deadline:
        found: list[int] = []

        def cb(hwnd, _lp):
            wpid = wintypes.DWORD(0)
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(wpid))
            if wpid.value == pid:
                buf = ctypes.create_unicode_buffer(256)
                user32.GetWindowTextW(hwnd, buf, 256)
                if buf.value == title:
                    found.append(int(hwnd))
                    return False
            return True

        user32.EnumWindows(EnumProc(cb), 0)
        if found:
            return found[0]
        time.sleep(0.02)
    return 0


def _run_uia_check(sync_dir: Path, proc: subprocess.Popen, deadline: float, clip: "Clipboard") -> None:
    """Subscribe a real IUIAutomation5 notification handler to Calculator's HWND and verify 0 / 1 / 1."""
    if not wait_for(sync_dir, "req-12", proc, deadline):
        raise RuntimeError("proc exited before req-12")
    hwnd_val = _find_pid_hwnd(proc.pid, "Calculator", max(1.0, min(10.0, deadline - time.monotonic())))
    if not hwnd_val:
        raise RuntimeError("Calculator HWND was not found for child PID")

    events: list[tuple[int, int, str, str]] = []
    ready = threading.Event()
    stop_ev = threading.Event()
    err_box: list[str] = []

    def uia_worker() -> None:
        ole32 = ctypes.WinDLL("ole32", use_last_error=True)
        ole32.CoInitializeEx.argtypes = [ctypes.c_void_p, wintypes.DWORD]
        ole32.CoInitializeEx.restype = ctypes.c_long
        ole32.CoCreateInstance.argtypes = [
            ctypes.POINTER(GUID), ctypes.c_void_p, wintypes.DWORD, ctypes.POINTER(GUID), ctypes.POINTER(ctypes.c_void_p)
        ]
        ole32.CoCreateInstance.restype = ctypes.c_long
        ole32.CoUninitialize.argtypes = []
        ole32.CoUninitialize.restype = None

        hr_co = ole32.CoInitializeEx(None, 0)  # COINIT_MULTITHREADED
        if hr_co < 0 and hr_co != -2147417850:  # RPC_E_CHANGED_MODE
            err_box.append(f"CoInitializeEx failed: {hr_co:#x}")
            ready.set()
            return

        refcount = [1]

        QI_FN = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, ctypes.POINTER(GUID), ctypes.POINTER(ctypes.c_void_p))
        ADDREF_FN = ctypes.WINFUNCTYPE(wintypes.ULONG, ctypes.c_void_p)
        RELEASE_FN = ctypes.WINFUNCTYPE(wintypes.ULONG, ctypes.c_void_p)
        HANDLE_FN = ctypes.WINFUNCTYPE(
            ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int,
            ctypes.c_wchar_p, ctypes.c_wchar_p
        )

        class HandlerVtbl(ctypes.Structure):
            _fields_ = [
                ("QueryInterface", QI_FN),
                ("AddRef", ADDREF_FN),
                ("Release", RELEASE_FN),
                ("HandleNotificationEvent", HANDLE_FN),
            ]

        class HandlerObj(ctypes.Structure):
            _fields_ = [("lpVtbl", ctypes.POINTER(HandlerVtbl))]

        def qi(this, riid, ppv):
            if not ppv:
                return -2147467261  # E_POINTER
            iid = riid.contents
            if iid == IID_IUnknown or iid == IID_IUIAutomationNotificationEventHandler:
                refcount[0] += 1
                ppv[0] = this
                return 0
            ppv[0] = None
            return -2147467262  # E_NOINTERFACE

        def addref(this):
            refcount[0] += 1
            return refcount[0]

        def release(this):
            refcount[0] = max(0, refcount[0] - 1)
            return refcount[0]

        def handle_ev(this, sender, nk, np, display, activity):
            events.append((int(nk), int(np), display or "", activity or ""))
            return 0

        vtbl = HandlerVtbl(QI_FN(qi), ADDREF_FN(addref), RELEASE_FN(release), HANDLE_FN(handle_ev))
        handler = HandlerObj(ctypes.pointer(vtbl))

        uia_ptr = ctypes.c_void_p()
        uia5_ptr = ctypes.c_void_p()
        el_ptr = ctypes.c_void_p()
        try:
            hr = ole32.CoCreateInstance(ctypes.byref(CLSID_CUIAutomation8), None, 1, ctypes.byref(IID_IUIAutomation), ctypes.byref(uia_ptr))
            if hr < 0 or not uia_ptr.value:
                err_box.append(f"CoCreateInstance failed: {hr:#x}")
                ready.set()
                return

            def vtbl_at(ptr: ctypes.c_void_p, idx: int) -> int:
                vt = ctypes.cast(ptr, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
                return int(vt[idx] or 0)

            QI_CALL = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, ctypes.POINTER(GUID), ctypes.POINTER(ctypes.c_void_p))
            REL_CALL = ctypes.WINFUNCTYPE(wintypes.ULONG, ctypes.c_void_p)
            EFH_CALL = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, wintypes.HWND, ctypes.POINTER(ctypes.c_void_p))
            ADD_NOT_CALL = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
            REM_ALL_CALL = ctypes.WINFUNCTYPE(ctypes.c_long, ctypes.c_void_p)

            hr = QI_CALL(vtbl_at(uia_ptr, 0))(uia_ptr, ctypes.byref(IID_IUIAutomation5), ctypes.byref(uia5_ptr))
            if hr < 0 or not uia5_ptr.value:
                err_box.append(f"QI IUIAutomation5 failed: {hr:#x}")
                ready.set()
                return
            hr = EFH_CALL(vtbl_at(uia_ptr, 6))(uia_ptr, wintypes.HWND(hwnd_val), ctypes.byref(el_ptr))
            if hr < 0 or not el_ptr.value:
                err_box.append(f"ElementFromHandle failed: {hr:#x}")
                ready.set()
                return
            hr = ADD_NOT_CALL(vtbl_at(uia5_ptr, 68))(uia5_ptr, el_ptr, TREESCOPE_SUBTREE, None, ctypes.byref(handler))
            if hr < 0:
                err_box.append(f"AddNotificationEventHandler failed: {hr:#x}")
                ready.set()
                return
            ready.set()
            stop_ev.wait(timeout=15.0)
            REM_ALL_CALL(vtbl_at(uia_ptr, 41))(uia_ptr)
        finally:
            def rel(ptr: ctypes.c_void_p) -> None:
                if ptr.value:
                    vt = ctypes.cast(ptr, ctypes.POINTER(ctypes.POINTER(ctypes.c_void_p))).contents
                    ctypes.WINFUNCTYPE(wintypes.ULONG, ctypes.c_void_p)(int(vt[2]))(ptr)
            rel(el_ptr)
            rel(uia5_ptr)
            rel(uia_ptr)
            if hr_co >= 0:
                ole32.CoUninitialize()

    t = threading.Thread(target=uia_worker, daemon=True)
    t.start()
    if not ready.wait(timeout=5.0):
        raise TimeoutError("UIA listener thread timed out starting")
    if err_box:
        raise RuntimeError(err_box[0])
    write_marker(sync_dir, "ack-12")
    for step_id, text, hold_s in (
        ("12-hold", "hold-esc", 0.4),
        ("12-pending-copy", "hold-copy", 0.6),
        ("12-pending-paste", "hold-paste", 0.6),
    ):
        if not hold_step(clip, sync_dir, step_id, text, hold_s, proc, deadline):
            stop_ev.set()
            t.join(timeout=3.0)
            raise RuntimeError(f"proc exited before req-{step_id}")
    if not wait_for(sync_dir, "done-12", proc, deadline):
        stop_ev.set()
        t.join(timeout=3.0)
        raise RuntimeError("proc exited before done-12")
    time.sleep(0.2)
    stop_ev.set()
    t.join(timeout=3.0)
    expected = [
        (2, 1, "Copying\u2026 Press Esc to cancel", "status"),
        (2, 1, "Copy cancelled", "status"),
        (2, 1, "Pasting\u2026 Press Esc to cancel", "status"),
        (2, 1, "Paste cancelled", "status"),
        (2, 1, "Copied", "status"),
        (2, 1, "Pasted", "status"),
    ]
    if events != expected:
        raise RuntimeError(f"UIA notifications mismatch: got {events!r}, expected {expected!r}")
    write_marker(sync_dir, "ok-12")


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


def hold_step(clip: Clipboard, sync_dir: Path, step: int | str, text: str | None, hold_s: float,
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
    owner = _OwnerWindow(sync_dir)
    deadline = time.monotonic() + 70.0
    proc = subprocess.Popen(
        [exe, "--clipboard-isolated", str(sync_dir)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        creationflags=subprocess.CREATE_NO_WINDOW,
    )
    try:
        steps = [
            (1, "initial", 1.05),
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
                    if wait_for(sync_dir, "req-8", proc, deadline):
                        owner.send(WM_OWNER_SLOW_DESTROY)
                        write_marker(sync_dir, "ack-8")
                        if wait_for(sync_dir, "req-8b", proc, deadline):
                            owner.send(WM_OWNER_SLOW_DESTROY_ESC)
                            write_marker(sync_dir, "ack-8b")
                            if wait_for(sync_dir, "req-9", proc, deadline):
                                owner.send(WM_OWNER_DELAY_RENDER)
                                write_marker(sync_dir, "ack-9")
                                if wait_for(sync_dir, "req-10", proc, deadline):
                                    clip.set_text("9" * (2 * 1024 * 1024))
                                    write_marker(sync_dir, "ack-10")
                                    if wait_for(sync_dir, "req-11", proc, deadline):
                                        clip.set_raw(CF_UNICODETEXT, b"4\x00\x00\xd8\x00\x00")
                                        write_marker(sync_dir, "ack-11")
                                        _run_uia_check(sync_dir, proc, deadline, clip)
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
        owner.close()


if __name__ == "__main__":
    sys.exit(main(sys.argv))
