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


def monitors(user):
    """The DPI and the top left corner of each monitor."""
    found = []

    @ct.WINFUNCTYPE(w.BOOL, w.HMONITOR, w.HDC, ct.POINTER(w.RECT), w.LPARAM)
    def each(monitor, _, bounds, __):
        x, y = w.UINT(), w.UINT()
        assert not ct.windll.shcore.GetDpiForMonitor(monitor, 0, ct.byref(x), ct.byref(y))
        found.append((x.value, bounds[0].left, bounds[0].top))
        return True

    assert user.EnumDisplayMonitors(None, None, each, 0)
    return found


def check(program, mode):
    user = ct.windll.user32
    user.FindWindowW.restype = w.HWND
    user.GetDC.restype = w.HDC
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
            def position(x, y):
                pt = w.POINT((x * dpi + 48) // 96, (y * dpi + 48) // 96)
                assert user.ClientToScreen(window, ct.byref(pt))
                return (pt.y & 65535) << 16 | (pt.x & 65535)

            def hit(x, y):
                pos = position(x, y)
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

            def lights(x, y, probe):
                """Whether a press at x, y changes the fill at the probe. The press is cancelled, so nothing acts."""
                rest = pixel(*probe)
                user.SendMessageW(window, 0x201, 1, ((y * dpi + 48) // 96) << 16 | ((x * dpi + 48) // 96))
                paint()
                pressed = pixel(*probe)
                user.SendMessageW(window, 0x1f, 0, 0)  # WM_CANCELMODE
                paint()
                assert pixel(*probe) == rest, 'the cancelled press stayed lit'
                return pressed != rest

            def pixel(x, y):
                dc = w.HDC(user.GetDC(window))
                try:
                    color = ct.windll.gdi32.GetPixel(dc, (x * dpi + 48) // 96, (y * dpi + 48) // 96)
                finally:
                    user.ReleaseDC(window, dc)
                assert color != -1, 'the window has no readable pixel'
                return color

            def command(code):
                user.SendMessageW(window, 0x112, code, 0)
                paint()

            if mode == '--dpi':
                # Windows itself changes the DPI when the window reaches a monitor with another scale.
                screens = {}
                for scale, x, y in monitors(user):
                    screens.setdefault(scale, (x + 60, y + 60))
                if len(screens) < 2:
                    print(f'ONE DPI ONLY: {sorted(screens)}')
                    raise SystemExit(3)  # test_window.py skips on this.
                route = [dpi, *(scale for scale in screens if scale != dpi), dpi]
                for scale in route:
                    assert user.SetWindowPos(window, None, *screens[scale], 0, 0, 0x15)  # Keep size, order and focus.
                    wait_for(lambda: user.GetDpiForWindow(window) == scale, f'no change to {scale} DPI')
                    dpi = scale
                    paint()
                    rect = w.RECT()
                    assert user.GetClientRect(window, ct.byref(rect))
                    assert (rect.right, rect.bottom) == tuple((v * dpi + 48) // 96 for v in (320, 481)), (dpi, rect.bottom)
                    row = [hit(x, 16) for x in (24, 112, 205, 251, 297)]
                    assert row == [3, 2, 8, 9, 20], (dpi, row)
                    assert [hit(112, y) for y in (31, 32)] == [2, 1], dpi  # The caption ends at 32.
                    # Each button of the first row lights up inside its own edges and not beside them.
                    for probe, points in (((8, 52), ((5, 35, True), (43, 69, True), (2, 52, False), (46, 52, False),
                                                     (24, 72, False))),
                                          ((280, 52), ((277, 35, True), (315, 69, True), (274, 52, False)))):
                        for x, y, inside in points:
                            assert lights(x, y, probe) == inside, (dpi, x, y, inside)
                user.SendMessageW(window, 0x112, 0xf060, 0)  # SC_CLOSE
                assert app.wait() == 0
                return
            rect = w.RECT()
            assert user.GetClientRect(window, ct.byref(rect))
            assert (rect.right, rect.bottom) == tuple((v * dpi + 48) // 96 for v in (320, 481)), rect.bottom
            assert hit(24, 16) == 3 and hit(112, 16) == 2  # HTSYSMENU and HTCAPTION
            assert hit(80, 32) == 1 and hit(24, 52) == 1  # HTCLIENT
            buttons = [hit(x, 16) for x in (205, 251, 297)]
            assert buttons == [8, 9, 20], buttons  # Includes HTMAXBUTTON for native Snap Layouts.
            initial = placement()
            for message in (0xa1, 0xa2):  # WM_NCLBUTTONDOWN and UP: the release opens the menu.
                assert user.PostMessageW(window, message, hit(24, 16), position(24, 16))
            wait_for(system_menu, 'caption icon did not open the system menu')
            user.PostMessageW(window, 0x1f, 0, 0)  # WM_CANCELMODE
            wait_for(lambda: not system_menu(), 'icon menu did not dismiss')
            assert placement() == initial
            user.PostMessageW(window, 0x104, 32, 0x20390001)  # WM_SYSKEYDOWN, Alt+Space
            wait_for(system_menu, 'system menu did not open')
            user.PostMessageW(window, 0x1f, 0, 0)  # WM_CANCELMODE
            wait_for(lambda: not system_menu(), 'system menu did not dismiss')
            assert initial == placement()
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
            # Invoke Move through the keyboard system menu.
            drag = hit(112, 16)
            assert drag == 2
            for _ in range(5):  # Under load Windows can drop an arrow key that comes just as the move starts.
                user.PostMessageW(window, 0x104, 32, 0x20390001)
                wait_for(system_menu, 'system menu did not reopen')
                user.PostMessageW(window, 0x100, ord('M'), 0)
                wait_for(moving, 'drag did not enter move mode')
                user.PostMessageW(window, 0x100, 0x27, 0)  # VK_RIGHT
                user.PostMessageW(window, 0x100, 13, 0)
                wait_for(lambda: not moving(), 'drag did not finish')
                if placement() != initial:
                    break
            moved = placement()
            assert moved[0] != initial[0] and moved[2] - moved[0] == initial[2] - initial[0], (initial, moved)
            initial = moved
            if mode:
                if mode == '--resized':
                    x, y, right, bottom = initial
                    assert user.SetWindowPos(window, None, x + 16, y + 12, right - x + 60, bottom - y + 40, 4)
                    paint()
                    initial = placement()
                    assert initial == (x + 16, y + 12, right + 76, bottom + 52), initial
                user.SendMessageW(window, 0xa3, hit(112, 16), position(112, 16))  # WM_NCLBUTTONDBLCLK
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
