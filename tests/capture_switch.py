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


def check(program, mode):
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
            def hit(x, y):
                pt = w.POINT((x * dpi + 48) // 96, (y * dpi + 48) // 96)
                assert user.ClientToScreen(window, ct.byref(pt))
                pos = (pt.y & 65535) << 16 | (pt.x & 65535)
                return user.SendMessageW(window, 0x84, 0, pos)  # WM_NCHITTEST

            def wait_for(condition, label):
                for _ in range(100):
                    if condition():
                        return
                    time.sleep(.01)
                raise AssertionError(label)

            def system_menu():
                info = GuiThreadInfo()
                info.cbSize = ct.sizeof(info)
                assert user.GetGUIThreadInfo(thread, ct.byref(info))
                return info.flags & 8  # GUI_SYSTEMMENUMODE

            def placement():
                rect = w.RECT()
                assert user.GetWindowRect(window, ct.byref(rect))
                return rect.left, rect.top, rect.right, rect.bottom

            def command(code):
                user.SendMessageW(window, 0x112, code, 0)
                paint()

            rect = w.RECT()
            assert user.GetClientRect(window, ct.byref(rect))
            assert (rect.right, rect.bottom) == tuple((v * dpi + 48) // 96 for v in (320, 481)), rect.bottom
            assert hit(24, 16) == 3 and hit(112, 16) == 2  # HTSYSMENU and HTCAPTION
            assert hit(80, 32) == 1 and hit(24, 52) == 1  # HTCLIENT
            buttons = [hit(x, 16) for x in (205, 251, 297)]
            assert buttons == [8, 9, 20], buttons  # Includes HTMAXBUTTON for native Snap Layouts.
            initial = placement()
            user.PostMessageW(window, 0x112, 0xf100, 32)  # SC_KEYMENU, VK_SPACE
            wait_for(system_menu, 'system menu did not open')
            user.PostMessageW(window, 0x1f, 0, 0)  # WM_CANCELMODE
            wait_for(lambda: not system_menu(), 'system menu did not dismiss')
            assert initial == placement()
            # The section's restore checkpoint runs both placements on a private desktop.
            # Invoke the native Move command and exercise its cancellation without global input.
            user.PostMessageW(window, 0x112, 0xf010, 0)
            def moving():
                info = GuiThreadInfo()
                info.cbSize = ct.sizeof(info)
                assert user.GetGUIThreadInfo(thread, ct.byref(info))
                return info.flags & 2  # GUI_INMOVESIZE
            wait_for(moving, 'move did not start')
            user.PostMessageW(window, 0x100, 27, 0)
            wait_for(lambda: not moving(), 'move did not cancel')
            assert placement() == initial
            if mode:
                if mode == '--resized':
                    x, y, right, bottom = initial
                    assert user.SetWindowPos(window, None, x + 16, y + 12, right - x + 60, bottom - y + 40, 4)
                    paint()
                    initial = placement()
                    assert initial == (x + 16, y + 12, right + 76, bottom + 52), initial
                user.SendMessageW(window, 0xa3, 2, 0)  # WM_NCLBUTTONDBLCLK, HTCAPTION
                wait_for(lambda: user.IsZoomed(window), 'double click did not maximise')
                assert placement() != initial
                command(0xf120)  # SC_RESTORE
                wait_for(lambda: not user.IsZoomed(window), "restore failed")
                assert placement() == initial, (initial, placement())
                command(0xf020)  # SC_MINIMIZE
                assert user.IsIconic(window)
                command(0xf120)
                wait_for(lambda: not user.IsIconic(window), "unminimise failed")
                assert placement() == initial, (initial, placement())
            point = (52 * dpi // 96 << 16) | (24 * dpi // 96)
            user.SendMessageW(window, 0x201, 1, point)  # WM_LBUTTONDOWN over navigation
            assert captured() == window.value, 'mouse was not captured'
            user.SendMessageW(window, 0x104, ord('2'), 1 << 29)  # WM_SYSKEYDOWN with Alt
            rect = w.RECT()
            assert user.GetClientRect(window, ct.byref(rect)) and rect.right == (474 * dpi + 48) // 96
            assert not captured(), 'page switch retained mouse capture'
            user.SendMessageW(window, 0x202, 0, point)
            paint()
            user.SendMessageW(window, 0x112, 0xf060, 0)  # SC_CLOSE
            status = app.wait()
            assert status == 0, f'Calculator exited with status {status}'
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == '__main__':
    if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
        raise SystemExit('Run through test_window.py on a private desktop')
    check(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
