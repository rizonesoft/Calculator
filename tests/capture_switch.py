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


def harmless(message, key):
    """Refuse what starts Windows' own Move or Size: it takes the real mouse pointer of this computer, from a private
    desktop too, and a person may be working. Those steps are in native_input.py, for hosted runners only."""
    # SC_SIZE and SC_MOVE, only named to be refused. real pointer: hosted
    command = message == 0x112 and key & 0xfff0 in (0xf000, 0xf010)  # WM_SYSCOMMAND
    letter = message in (0x100, 0x102, 0x104, 0x106) and chr(key & 0xffff).upper() in 'MS'  # Of the system menu.
    edge = message == 0xa1 and key in (2, 4, *range(10, 18))  # A press on the caption, the size box or a border.
    if command or letter or edge:
        raise PermissionError(f'message {message:#x} with {key:#x} moves the real pointer: hosted runners only')
    return message, key


def post(window, message, key, detail):
    return ct.windll.user32.PostMessageW(window, *harmless(message, key), detail)


def send(window, message, key, detail):
    return ct.windll.user32.SendMessageW(window, *harmless(message, key), detail)


def keep_on_top(user, window, dpi, placement, paint, hit):
    """The small window stays in front of a window opened later, and both windows come back where they were."""
    user.CreateWindowExW.restype = user.GetWindow.restype = w.HWND
    user.CreateWindowExW.argtypes = [w.DWORD, w.LPCWSTR, w.LPCWSTR, w.DWORD, ct.c_int, ct.c_int, ct.c_int, ct.c_int,
                                     w.HWND, w.HMENU, w.HINSTANCE, w.LPVOID]

    def press(x, y):
        point = (y * dpi + 48) // 96 << 16 | (x * dpi + 48) // 96
        send(window, 0x201, 1, point)
        send(window, 0x202, 0, point)
        paint()

    def client():
        rect = w.RECT()
        assert user.GetClientRect(window, ct.byref(rect))
        return rect.right, rect.bottom

    def in_front(other):
        """Whether Calculator stays above a non-topmost window brought to the top of the non-topmost band."""
        # On an inactive private desktop, HWND_TOP can be ignored across processes; promoting and immediately
        # demoting other moves it to the top of the non-topmost band without touching Calculator.
        assert user.SetWindowPos(other, w.HWND(-1), 0, 0, 0, 0, 0x13)  # HWND_TOPMOST
        assert user.SetWindowPos(other, w.HWND(-2), 0, 0, 0, 0, 0x13)  # HWND_NOTOPMOST
        assert not (user.GetWindowLongW(other, -20) & 8)
        above = other
        while above := user.GetWindow(above if isinstance(above, w.HWND) else w.HWND(above), 3):  # GW_HWNDPREV
            if above == window.value:
                return True
        return False

    def stays():
        return bool(user.GetWindowLongW(window, -20) & 8)  # GWL_EXSTYLE, WS_EX_TOPMOST

    user.SetWindowPos.argtypes = [w.HWND, w.HWND, ct.c_int, ct.c_int, ct.c_int, ct.c_int, w.UINT]
    full = placement()
    assert not stays()
    press(151, 52)
    size = tuple((v * dpi + 48) // 96 for v in (248, 305))
    assert client() == size, client()
    left, top, right, bottom = placement()
    other = w.HWND(user.CreateWindowExW(0, 'Static', 'Opened later', 0x10cf0000, left, top, 300, 300,
                                        None, None, None, None))
    assert other.value and stays() and in_front(other), 'a window opened later is in front of the small window'
    row = [hit(x, 16) for x in (24, 80, 98, 113, 128, 140, 180, 225)]
    assert row == [3, 2, 1, 1, 1, 8, 9, 20], row  # The button keeps the points it shares with the native ones.
    # The button takes the whole height of the title bar, and beside it is the strip to drag.
    # At 113 it lies over Windows' own buttons, at 98 it does not: there the edge that sizes a window would come first.
    assert [hit(x, y) for x in (98, 113) for y in (0, 1, 10, 31)] == [1] * 8, [hit(98, y) for y in (0, 1, 10, 31)]
    assert [hit(80, y) for y in (10, 31, 32)] == [2, 2, 1]
    assert user.SetWindowPos(window, None, left + 30, top + 40, 0, 0, 0x15)
    small = placement()
    send(window, 0x100, 27, 0)  # Escape
    send(window, 0x101, 27, 0)
    paint()
    assert placement() == full, (full, placement())
    assert not stays() and not in_front(other), 'the full window still stays in front'
    press(151, 52)
    assert placement() == small and stays() and in_front(other), (small, placement())
    # Minimizing, maximizing and restoring keep the small window within its limits and in front.
    user.ShowWindow(window, 6)  # SW_MINIMIZE
    assert user.IsIconic(window), 'the small window did not minimize'
    user.ShowWindow(window, 9)  # SW_RESTORE
    paint()
    assert not user.IsIconic(window) and placement() == small and stays() and in_front(other), (small, placement())
    max_width = (400 * dpi + 48) // 96
    user.ShowWindow(window, 3)  # SW_MAXIMIZE
    paint()
    cw, ch = client()
    assert size[0] <= cw <= max_width and ch == size[1], ((cw, ch), size, max_width)
    assert stays() and in_front(other), 'the maximized small window is not in front'
    user.ShowWindow(window, 9)  # SW_RESTORE
    paint()
    assert placement() == small and stays() and in_front(other), (small, placement())
    press(113, 31)
    assert placement() == full and not stays() and not in_front(other), (full, placement())
    user.DestroyWindow(other)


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
                return send(window, 0x84, 0, pos)  # WM_NCHITTEST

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
                send(window, 0x201, 1, ((y * dpi + 48) // 96) << 16 | ((x * dpi + 48) // 96))
                paint()
                pressed = pixel(*probe)
                send(window, 0x1f, 0, 0)  # WM_CANCELMODE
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
                send(window, 0x112, code, 0)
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
                send(window, 0x112, 0xf060, 0)  # SC_CLOSE
                assert app.wait() == 0
                return
            if mode == '--small':
                keep_on_top(user, window, dpi, placement, paint, hit)
                send(window, 0x112, 0xf060, 0)  # SC_CLOSE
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
                assert post(window, message, hit(24, 16), position(24, 16))
            wait_for(system_menu, 'caption icon did not open the system menu')
            post(window, 0x1f, 0, 0)  # WM_CANCELMODE
            wait_for(lambda: not system_menu(), 'icon menu did not dismiss')
            assert placement() == initial
            post(window, 0x104, 32, 0x20390001)  # WM_SYSKEYDOWN, Alt+Space
            wait_for(system_menu, 'system menu did not open')
            post(window, 0x1f, 0, 0)  # WM_CANCELMODE
            wait_for(lambda: not system_menu(), 'system menu did not dismiss')
            assert initial == placement()
            if mode:
                if mode == '--resized':
                    x, y, right, bottom = initial
                    assert user.SetWindowPos(window, None, x + 16, y + 12, right - x + 60, bottom - y + 40, 4)
                    paint()
                    initial = placement()
                    assert initial == (x + 16, y + 12, right + 76, bottom + 52), initial
                send(window, 0xa3, hit(112, 16), position(112, 16))  # WM_NCLBUTTONDBLCLK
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
            send(window, 0x201, 1, point)  # WM_LBUTTONDOWN over navigation
            assert captured() == window.value, 'mouse was not captured'
            send(window, 0x104, ord('2'), 1 << 29)  # WM_SYSKEYDOWN with Alt
            rect = w.RECT()
            assert user.GetClientRect(window, ct.byref(rect)) and rect.right == (474 * dpi + 48) // 96
            assert not captured(), 'page switch retained mouse capture'
            send(window, 0x202, 0, point)
            paint()
            send(window, 0x112, 0xf060, 0)  # SC_CLOSE
            status = app.wait()
            assert status == 0, f'Calculator exited with status {status}'
        finally:
            if app.poll() is None:
                app.kill()


if __name__ == '__main__':
    if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
        raise SystemExit('Run through test_window.py on a private desktop')
    check(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else None)
