"""Drive one Calculator on an SDK private desktop and observe its real mouse capture."""
import ctypes as ct
from ctypes import wintypes as w
import os
import subprocess
import sys
import time


class GuiThreadInfo(ct.Structure):
    _fields_ = [('cbSize', w.DWORD), ('flags', w.DWORD), ('active', w.HWND),
                ('focus', w.HWND), ('capture', w.HWND), ('menu', w.HWND),
                ('move', w.HWND), ('caret', w.HWND), ('rect', w.RECT)]


def check(program):
    user = ct.windll.user32
    user.FindWindowW.restype = w.HWND
    user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
    with subprocess.Popen([program]) as app:
        try:
            for _ in range(100):
                window = w.HWND(user.FindWindowW(None, 'Calculator'))
                pid = w.DWORD()
                thread = user.GetWindowThreadProcessId(window, ct.byref(pid))
                if pid.value == app.pid and user.IsWindowVisible(window):
                    break
                time.sleep(.05)
            else:
                raise AssertionError('Calculator window did not open')

            def captured():
                info = GuiThreadInfo()
                info.cbSize = ct.sizeof(info)
                if not user.GetGUIThreadInfo(thread, ct.byref(info)):
                    raise ct.WinError()
                return info.capture

            def paint():
                # Synchronous input and close can overtake queued WM_PAINT. Settle the
                # actual client before driving it and before testing a clean shutdown.
                if not user.RedrawWindow(window, None, None, 0x101):  # RDW_INVALIDATE | RDW_UPDATENOW
                    raise ct.WinError()

            paint()
            dpi = user.GetDpiForWindow(window)
            point = (52 * dpi // 96 << 16) | (24 * dpi // 96)
            user.SendMessageW(window, 0x201, 1, point)  # WM_LBUTTONDOWN over navigation
            assert captured() == window.value, 'mouse was not captured'
            user.SendMessageW(window, 0x104, ord('2'), 1 << 29)  # WM_SYSKEYDOWN with Alt
            rect = w.RECT()
            assert user.GetClientRect(window, ct.byref(rect)) and rect.right == (474 * dpi + 48) // 96
            assert not captured(), 'page switch retained mouse capture'
            user.SendMessageW(window, 0x202, 0, point)
            paint()
            user.SendMessageW(window, 0x10, 0, 0)
            status = app.wait()
            assert status == 0, f'Calculator exited with status {status}'
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == '__main__':
    if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
        raise SystemExit('Run through test_window.py on a private desktop')
    check(sys.argv[1])
