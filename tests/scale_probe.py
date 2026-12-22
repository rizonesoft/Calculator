"""What Windows sends a window when the scale of its display changes. A probe for D01 T02 section 10, not a test."""
import ctypes as ct
from ctypes import wintypes as w
import os
import sys
import time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import native_input as n

if not n.hosted(os.environ, os.name):
    raise SystemExit(n.REFUSED)
u = ct.WinDLL('user32', use_last_error=True)
u.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
PROC = ct.WINFUNCTYPE(ct.c_ssize_t, w.HWND, w.UINT, w.WPARAM, w.LPARAM)
u.DefWindowProcW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
u.DefWindowProcW.restype = ct.c_ssize_t
u.CreateWindowExW.restype = w.HWND


class Class(ct.Structure):
    _fields_ = [('style', w.UINT), ('proc', PROC), ('a', ct.c_int), ('b', ct.c_int), ('instance', w.HINSTANCE), ('icon', w.HICON),
                ('cursor', w.HANDLE), ('brush', w.HBRUSH), ('menu', w.LPCWSTR), ('name', w.LPCWSTR)]


class Pos(ct.Structure):
    _fields_ = [('window', w.HWND), ('after', w.HWND), ('x', ct.c_int), ('y', ct.c_int), ('cx', ct.c_int), ('cy', ct.c_int), ('flags', w.UINT)]


start, depth = time.monotonic(), 0


def say(*what):
    print(f'    {time.monotonic() - start:6.2f}', *what, flush=True)


def fit(window, dpi, rect):
    global depth
    outer, inner = w.RECT(), w.RECT()
    depth += 1
    for turn in range(2):
        u.GetWindowRect(window, ct.byref(outer))
        u.GetClientRect(window, ct.byref(inner))
        cx = (320 * dpi + 48) // 96 + outer.right - outer.left - inner.right
        cy = (481 * dpi + 48) // 96 + outer.bottom - outer.top - inner.bottom
        u.SetWindowPos(window, None, rect.left, rect.top, cx, cy, 0x14)
    depth -= 1


@PROC
def proc(window, message, wide, long):
    if message == 0x2e0:
        r = w.RECT.from_address(long)
        say('WM_DPICHANGED', wide & 0xffff, 'offers', r.right - r.left, r.bottom - r.top)
        fit(window, wide & 0xffff, r)
        return 0
    if message in (0x46, 0x47) and not Pos.from_address(long).flags & 1:
        p = Pos.from_address(long)
        say('  ' * depth + ('CHANGING' if message == 0x46 else 'CHANGED'), p.x, p.y, p.cx, p.cy, hex(p.flags), 'ours' if depth else 'WINDOWS',
            'dpi', u.GetDpiForWindow(window), 'sent' if u.InSendMessageEx(None) else 'own')
    elif message in (0x7e, 0x1a, 0x24, 0x2e4):
        say('  ' * depth + {0x7e: 'DISPLAYCHANGE', 0x1a: 'SETTINGCHANGE', 0x24: 'MINMAX', 0x2e4: 'GETDPISCALEDSIZE'}[message])
    if message == 0x2e4:
        frame = w.RECT()
        u.AdjustWindowRectExForDpi(ct.byref(frame), 0xcf0000, False, 0x100, wide)
        size = w.SIZE.from_address(long)
        size.cx = (320 * wide + 48) // 96 + frame.right - frame.left
        size.cy = (481 * wide + 48) // 96 + frame.bottom - frame.top
        return 1
    return u.DefWindowProcW(window, message, wide, long)


kind = Class(proc=proc, name='probe')
assert u.RegisterClassW(ct.byref(kind))
display = n.Display(u)
left, top = display.settle()
window = w.HWND(u.CreateWindowExW(0, 'probe', 'probe', 0xcf0000, left + 40, top + 40, 336, 520, None, None, None, None))
u.ShowWindow(window, 5)
fit(window, u.GetDpiForWindow(window), w.RECT(left + 40, top + 40))
display.scales()
message = w.MSG()
for percent in (125, 150, 175, 200, 225, 250, 300, 250, 225, 200, 100, 300, 225, 100, 250, 300, 100):
    print(f'  to {percent}%', flush=True)
    start = time.monotonic()
    display.scale(percent)
    while time.monotonic() < start + 3:
        while u.PeekMessageW(ct.byref(message), None, 0, 0, 1):
            u.DispatchMessageW(ct.byref(message))
        time.sleep(.005)
    inner = w.RECT()
    u.GetClientRect(window, ct.byref(inner))
    dpi = 96 * percent // 100
    print(f'  {percent}%', inner.right, inner.bottom, 'EXACT' if (inner.right, inner.bottom) == ((320 * dpi + 48) // 96, (481 * dpi + 48) // 96) else 'WRONG', flush=True)
