"""Operate Calculator's title bar with real mouse, touch and pen input. Hosted GitHub Windows runners only.

A private desktop receives no real input, and injected input on a person's own desktop could land in their work. So this
runs where nobody works, and refuses everywhere else before it opens a window.
"""
import ctypes as ct
from ctypes import wintypes as w
import faulthandler
import os
import subprocess
import sys
import time
import traceback

REFUSED = 77
HOSTED = {'CI': 'true', 'GITHUB_ACTIONS': 'true', 'RUNNER_ENVIRONMENT': 'github-hosted'}
TOUCH, PEN = 2, 3
SCALES = (100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500)  # The steps Windows offers.
DOWN, MOVE, UP, CANCEL = 0x10006, 0x20006, 0x40000, 0x48000  # Contact flags of POINTER_INFO.


def hosted(env, name):
    return name == 'nt' and all(env.get(key) == value for key, value in HOSTED.items())


class Mouse(ct.Structure):
    _fields_ = [('dx', w.LONG), ('dy', w.LONG), ('data', w.DWORD), ('flags', w.DWORD), ('time', w.DWORD),
                ('extra', ct.c_size_t)]


class Key(ct.Structure):
    _fields_ = [('key', w.WORD), ('scan', w.WORD), ('flags', w.DWORD), ('time', w.DWORD), ('extra', ct.c_size_t)]


class Either(ct.Union):
    _fields_ = [('mouse', Mouse), ('key', Key)]


class Input(ct.Structure):
    _fields_ = [('type', w.DWORD), ('u', Either)]


class PointerInfo(ct.Structure):
    _fields_ = [('type', w.DWORD), ('id', w.UINT), ('frame', w.UINT), ('flags', w.DWORD), ('device', w.HANDLE),
                ('window', w.HWND), ('pixel', w.POINT), ('himetric', w.POINT), ('raw_pixel', w.POINT),
                ('raw_himetric', w.POINT), ('time', w.DWORD), ('history', w.UINT), ('data', w.INT),
                ('keys', w.DWORD), ('counter', ct.c_uint64), ('change', w.INT)]


class TouchInfo(ct.Structure):
    _fields_ = [('pointer', PointerInfo), ('flags', w.DWORD), ('mask', w.DWORD), ('contact', w.RECT),
                ('raw_contact', w.RECT), ('orientation', w.UINT), ('pressure', w.UINT)]


class PenInfo(ct.Structure):
    _fields_ = [('pointer', PointerInfo), ('flags', w.DWORD), ('mask', w.DWORD), ('pressure', w.UINT),
                ('rotation', w.UINT), ('tilt_x', w.INT), ('tilt_y', w.INT)]


class Contact(ct.Union):
    _fields_ = [('touch', TouchInfo), ('pen', PenInfo)]


class TypeInfo(ct.Structure):
    _fields_ = [('type', w.DWORD), ('u', Contact)]


class GuiThreadInfo(ct.Structure):
    _fields_ = [('cbSize', w.DWORD), ('flags', w.DWORD), ('active', w.HWND), ('focus', w.HWND),
                ('capture', w.HWND), ('menu', w.HWND), ('move', w.HWND), ('caret', w.HWND), ('rect', w.RECT)]


CONSOLES = 'ConsoleWindowClass', 'CASCADIA_HOSTING_WINDOW_CLASS', '#32770'  # And the messages of the image.


def wait_for(condition, label, seconds=5):
    end = time.monotonic() + seconds
    while not condition():
        if time.monotonic() > end:
            raise AssertionError(label)
        time.sleep(.02)


class Desk:
    """The real input of this desktop and the one window that receives it."""

    def __init__(self, program):
        self.user = user = ct.WinDLL('user32', use_last_error=True)
        for name in ('FindWindowW', 'WindowFromPoint', 'GetAncestor', 'GetForegroundWindow', 'CreateSyntheticPointerDevice'):
            getattr(user, name).restype = w.HANDLE
        user.WindowFromPoint.argtypes = [w.POINT]
        user.GetClipboardData.restype = w.HANDLE
        user.InjectSyntheticPointerInput.argtypes = [w.HANDLE, ct.POINTER(TypeInfo), w.UINT]
        user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
        self.app = subprocess.Popen([program])
        self.pens = {}
        self.window = None

        def opened():
            window = user.FindWindowW(None, 'Calculator')
            pid = w.DWORD()
            self.thread = user.GetWindowThreadProcessId(w.HWND(window), ct.byref(pid))
            self.window = w.HWND(window)
            return pid.value == self.app.pid and user.IsWindowVisible(self.window)

        try:
            wait_for(opened, 'Calculator did not open', 20)
            wait_for(self.drawn, 'Calculator did not draw its title bar')
            self.front()
        except BaseException:
            self.end()
            raise

    def aside(self):
        """Put the job's own consoles and the image's messages away. More of them can open at any time."""
        for other, (name, _) in windows(self.user).items():
            if name == 'CASCADIA_HOSTING_WINDOW_CLASS':  # Windows on ARM offers to update WSL in a Terminal of its own.
                subprocess.run(['taskkill', '/f', '/im', 'wsl.exe'], capture_output=True)
            if name in CONSOLES:
                self.user.ShowWindowAsync(w.HWND(other), 6)  # SW_MINIMIZE

    def front(self):
        """A program that starts on its own can stay behind what the image has open. Then a click brings it forward."""
        self.aside()
        in_front = lambda: self.user.GetForegroundWindow() == self.window.value
        try:
            wait_for(in_front, '', 3)
        except AssertionError:
            print('  in front:', windows(self.user).get(self.user.GetForegroundWindow()), 'of',
                  list(windows(self.user).values()), flush=True)
            for order in (-1, -2):  # Above everything once, and then an ordinary window at the front.
                self.sure(self.user.SetWindowPos(self.window, w.HWND(order), 0, 0, 0, 0, 0x13))
            self.click(*self.screen(112, 16))
            wait_for(in_front, 'Calculator did not come to the front')

    def drawn(self):
        """The first frame sets the title bar and the size. Input can arrive before it."""
        client = w.RECT()
        self.sure(self.user.GetClientRect(self.window, ct.byref(client)))
        dpi = self.user.GetDpiForWindow(self.window)
        left, top, right, bottom = self.place()
        return (client.right, client.bottom) == tuple((v * dpi + 48) // 96 for v in (320, 481)) and \
            bottom - top - client.bottom < 20 * dpi // 96  # A title bar of Windows' own is taller.

    def end(self):
        if self.app.poll() is None:
            self.app.kill()
            self.app.wait()

    def sure(self, result):
        if not result:
            raise ct.WinError(ct.get_last_error())
        return result

    def place(self):
        rect = w.RECT()
        self.sure(self.user.GetWindowRect(self.window, ct.byref(rect)))
        return rect.left, rect.top, rect.right, rect.bottom

    def screen(self, x, y):
        """A client point in design pixels as a screen point, which must belong to Calculator."""
        dpi = self.user.GetDpiForWindow(self.window)
        point = w.POINT((x * dpi + 48) // 96, (y * dpi + 48) // 96)
        self.sure(self.user.ClientToScreen(self.window, ct.byref(point)))
        owner = lambda: self.user.GetAncestor(w.HWND(self.user.WindowFromPoint(point)), 2)
        if owner() != self.window.value:
            self.aside()
            time.sleep(1)
        top = owner()
        if top != self.window.value:
            name, rect, pid = ct.create_unicode_buffer(128), w.RECT(), w.DWORD()
            self.user.GetClassNameW(w.HWND(top), name, 128)
            self.user.GetWindowRect(w.HWND(top), ct.byref(rect))
            self.user.GetWindowThreadProcessId(w.HWND(top), ct.byref(pid))
            tasks = subprocess.run(['tasklist', '/fi', f'pid eq {pid.value}', '/fo', 'csv', '/nh'], capture_output=True, text=True)
            raise AssertionError(f'{x}, {y} belongs to {name.value} at {rect.left, rect.top, rect.right, rect.bottom}, '
                                 f'{tasks.stdout.strip()}')
        return point.x, point.y

    def state(self, bit):
        info = GuiThreadInfo(cbSize=ct.sizeof(GuiThreadInfo))
        self.sure(self.user.GetGUIThreadInfo(self.thread, ct.byref(info)))
        return bool(info.flags & bit)

    def moving(self):
        return self.state(2)

    def mouse(self, x, y, flags=0):
        left, top, width, height = (self.user.GetSystemMetrics(n) for n in (76, 77, 78, 79))
        scaled = [((v - low) * 65535 + (size - 1) // 2) // (size - 1)
                  for v, low, size in ((x, left, width), (y, top, height))]
        event = Input(0, Either(mouse=Mouse(*scaled, 0, 0xc001 | flags, 0, 0)))  # Move, absolute, whole desktop.
        assert self.user.SendInput(1, ct.byref(event), ct.sizeof(event)) == 1
        time.sleep(.03)

    def click(self, x, y):
        self.mouse(x, y)
        self.mouse(x, y, 2)
        self.mouse(x, y, 4)

    def key(self, *keys):
        # Ctrl+C in the console that runs this job would end the job.
        assert self.user.GetForegroundWindow() == self.window.value, 'the keys would go to another window'
        for up, order in ((0, keys), (2, keys[::-1])):
            for key in order:
                event = Input(1, Either(key=Key(key, 0, up, 0, 0)))
                assert self.user.SendInput(1, ct.byref(event), ct.sizeof(event)) == 1
                time.sleep(.02)

    def contact(self, kind, x, y, flags):
        if kind not in self.pens:
            self.pens[kind] = w.HANDLE(self.sure(self.user.CreateSyntheticPointerDevice(kind, 1, 1)))
        info = TypeInfo(type=kind)
        pointer = info.u.touch.pointer if kind == TOUCH else info.u.pen.pointer
        pointer.type, pointer.id, pointer.flags = kind, 1, flags
        pointer.pixel = w.POINT(x, y)
        if kind == TOUCH:
            info.u.touch.mask, info.u.touch.pressure = 5, 512  # Contact area and pressure.
            info.u.touch.contact = w.RECT(x - 2, y - 2, x + 2, y + 2)
        else:
            info.u.pen.mask, info.u.pen.pressure = 1, 512
        self.sure(self.user.InjectSyntheticPointerInput(self.pens[kind], ct.byref(info), 1))
        time.sleep(.03)

    def value(self):
        """What Ctrl+C copies: the number on the display."""
        self.sure(self.user.OpenClipboard(None))
        self.user.EmptyClipboard()
        self.user.CloseClipboard()
        self.key(0x11, ord('C'))
        wait_for(lambda: self.user.IsClipboardFormatAvailable(13), 'nothing was copied')
        kernel = ct.WinDLL('kernel32')
        kernel.GlobalLock.restype = ct.c_void_p
        kernel.GlobalLock.argtypes = kernel.GlobalUnlock.argtypes = [w.HANDLE]
        wait_for(lambda: self.user.OpenClipboard(None), 'the clipboard stayed busy')
        try:
            handle = w.HANDLE(self.user.GetClipboardData(13))
            text = ct.wstring_at(self.sure(kernel.GlobalLock(handle)))
            kernel.GlobalUnlock(handle)
            return text
        finally:
            self.user.CloseClipboard()


def drag(desk, kind):
    """Drag the title bar by the same distance with the mouse, a finger or a pen, then drag and cancel."""
    size = lambda box: (box[2] - box[0], box[3] - box[1])
    act = {
        None: lambda x, y, phase: desk.mouse(x, y, {DOWN: 2, UP: 4}.get(phase, 0)),
    }.get(kind, lambda x, y, phase: desk.contact(kind, x, y, phase))
    before = desk.place()
    x, y = desk.screen(112, 16)
    if kind is None:
        desk.mouse(x, y)
    act(x, y, DOWN)
    for step in range(1, 13):
        act(x + 5 * step, y + 4 * step, MOVE)
    act(x + 60, y + 48, UP)
    wait_for(lambda: not desk.moving(), 'the drag did not end')
    wait_for(lambda: desk.place() != before, 'the title bar did not drag')
    after = desk.place()
    # Windows starts a drag after a few pixels, for a finger and a pen after a few more.
    assert size(after) == size(before) and 20 <= after[0] - before[0] <= 64 and 16 <= after[1] - before[1] <= 52, \
        (before, after)

    x, y = desk.screen(112, 16)
    act(x, y, DOWN)
    for step in range(1, 9):
        act(x - 5 * step, y - 4 * step, MOVE)
    wait_for(desk.moving, 'the second drag did not start')
    desk.key(27)
    wait_for(lambda: not desk.moving(), 'Escape did not cancel the drag')
    act(x - 40, y - 32, UP if kind is None else CANCEL)
    assert desk.place() == after, (after, desk.place())


def buttons(desk, press):
    """Minimise, maximise and restore with the native buttons. The rectangle comes back exactly."""
    user, window = desk.user, desk.window
    before = desk.place()
    press(*desk.screen(251, 16))
    wait_for(lambda: user.IsZoomed(window), 'the button did not maximise')
    dpi = user.GetDpiForWindow(window)
    client = w.RECT()
    desk.sure(user.GetClientRect(window, ct.byref(client)))
    press(*desk.screen(client.right * 96 // dpi - 69, 12))
    wait_for(lambda: not user.IsZoomed(window), 'the button did not restore')
    wait_for(lambda: desk.place() == before, f'restored elsewhere: {before}')
    press(*desk.screen(205, 16))
    wait_for(lambda: user.IsIconic(window), 'the button did not minimise')
    user.ShowWindow(window, 9)  # SW_RESTORE, as the taskbar does.
    wait_for(lambda: not user.IsIconic(window) and desk.place() == before, 'it did not come back in place')
    wait_for(lambda: user.GetForegroundWindow() == window.value, 'it did not come back to the front')


def system_menu(desk, press):
    """The icon opens the system menu and Escape puts it away."""
    before = desk.place()
    press(*desk.screen(24, 16))
    wait_for(lambda: desk.state(8), 'the icon did not open the system menu')  # GUI_SYSTEMMENUMODE
    time.sleep(.5)
    assert desk.state(8), 'the system menu closed on its own'
    desk.key(27)
    wait_for(lambda: not desk.state(4), 'Escape did not close the system menu')  # GUI_INMENUMODE
    assert desk.place() == before


def windows(user):
    """Every top-level window that shows. EnumWindows leaves out those of Windows itself, such as the snap choices."""
    user.FindWindowExW.restype = w.HWND
    user.FindWindowExW.argtypes = [w.HWND, w.HWND, w.LPCWSTR, w.LPCWSTR]
    found, window = {}, None
    while window := user.FindWindowExW(None, window, None, None):
        if window in found:
            break
        rect, name, cloaked = w.RECT(), ct.create_unicode_buffer(128), w.DWORD()
        user.GetWindowRect(w.HWND(window), ct.byref(rect))
        user.GetClassNameW(w.HWND(window), name, 128)
        ct.windll.dwmapi.DwmGetWindowAttribute(w.HWND(window), 14, ct.byref(cloaked), 4)
        shows = user.IsWindowVisible(w.HWND(window)) and not cloaked.value and rect.right > rect.left and rect.bottom > rect.top
        found[window] = shows and (name.value, (rect.left, rect.top, rect.right, rect.bottom))
    return {window: what for window, what in found.items() if what}


STANDARD_WINDOW = """
import ctypes, tkinter
ctypes.windll.user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
window = tkinter.Tk()
window.title('Standard window')
window.geometry('500x300+%d+20' % (window.winfo_screenwidth() - 600))
window.mainloop()
"""


def choices(desk, window, kind, x, y):
    """What Windows opens over a maximise button that the pointer rests on, or that a finger or a pen holds, and whether
    the window is another size once the contact is cancelled."""
    def place():
        rect = w.RECT()
        desk.sure(desk.user.GetWindowRect(window, ct.byref(rect)))
        return rect.left, rect.top, rect.right, rect.bottom

    was = place()
    before = set(windows(desk.user))
    if kind is None:
        for step in range(-8, 1):  # The pointer comes over the button and rests there.
            desk.mouse(x + step, y)
            time.sleep(.03)
    else:
        desk.contact(kind, x, y, DOWN)
    seen, end = {}, time.monotonic() + (3 if kind is None else 7)  # A long hold is a gesture of its own.
    while time.monotonic() < end:
        if kind is not None:
            desk.contact(kind, x, y, MOVE)
        for other, what in windows(desk.user).items():
            name, (left, top, right, _) = what
            if other not in before and other not in seen:
                print('  opened', what, 'over', (x, y), flush=True)
            if other not in before and name not in CONSOLES and left <= x <= right and y - 16 <= top <= y + 160:  # Under the button.
                seen[other] = what
        time.sleep(.05)
    if kind is not None:
        desk.contact(kind, x, y, CANCEL)
    time.sleep(.5)
    now = place()
    if now != was:
        desk.user.ShowWindow(window, 9)  # SW_RESTORE
        time.sleep(.5)
    desk.mouse(*desk.screen(112, 16))
    wait_for(lambda: not set(seen) & set(windows(desk.user)), 'the snap choices stayed')
    return sorted({name for name, _ in seen.values()}), now != was


def probe(desk):
    user = desk.user

    def watch(label, act, seconds=6):
        before, screen = windows(user), w.HDC(user.GetDC(None))
        points = [(x, y) for x in range(0, user.GetSystemMetrics(0), 16) for y in range(0, user.GetSystemMetrics(1), 16)]
        old = [ct.windll.gdi32.GetPixel(screen, *point) for point in points]
        act()
        end, seen = time.monotonic() + seconds, {}
        while time.monotonic() < end:
            for other, what in windows(user).items():
                if before.get(other) != what:
                    seen[other] = what
            time.sleep(.05)
        new = [ct.windll.gdi32.GetPixel(screen, *point) for point in points]
        user.ReleaseDC(None, screen)
        differ = [point for point, a, b in zip(points, old, new) if a != b]
        area = differ and [min(x for x, _ in differ), min(y for _, y in differ), max(x for x, _ in differ), max(y for _, y in differ)]
        print('  probe pixels', label, len(differ), 'in', area, 'Calculator', desk.place(), flush=True)
        print('  probe', label, list(seen.values()), 'cursor', cursor(), 'metrics',
              [user.GetSystemMetrics(n) for n in (19, 43, 94, 95, 0, 1)], flush=True)

    def cursor():
        at = w.POINT()
        user.GetCursorPos(ct.byref(at))
        return at.x, at.y

    def rest():
        x, y = desk.screen(251, 16)
        for step in range(-40, 1):
            desk.mouse(x + step, y)
            time.sleep(.03)

    for size in ('small', 'large'):
        if size == 'large':
            print('  probe display', Display(user).largest())
            desk.front()
        watch(size + ' rest', rest)
        desk.front()
        desk.mouse(*desk.screen(112, 100))
        watch(size + ' win+z', lambda: desk.key(0x5B, ord('Z')))
        desk.key(27)
        time.sleep(1)


def snap(desk, kind):
    """Calculator's maximise button opens the same snap choices as the one of a standard window."""
    user, place = desk.user, desk.place()
    ours = choices(desk, desk.window, kind, *desk.screen(251, 16))
    assert desk.place() == place
    other = subprocess.Popen([sys.executable, '-c', STANDARD_WINDOW])
    try:
        wait_for(lambda: user.IsWindowVisible(w.HWND(user.FindWindowW(None, 'Standard window'))), 'no standard window', 20)
        time.sleep(.5)
        window, rect = w.HWND(user.FindWindowW(None, 'Standard window')), w.RECT()
        desk.sure(user.GetWindowRect(window, ct.byref(rect)))
        y = rect.top + 16
        button = [x for x in range(rect.left, rect.right) if user.SendMessageW(window, 0x84, 0, y << 16 | x & 0xffff) == 9]
        standard = choices(desk, window, kind, sum(button) // len(button), y)
    finally:
        other.kill()
        other.wait()
    print('  over the maximise button:', ours, 'and of a standard window:', standard, flush=True)
    user.SetForegroundWindow(desk.window)
    wait_for(lambda: user.GetForegroundWindow() == desk.window.value, 'Calculator did not come back to the front')
    # The hosted images show no choices for any window, Windows 11 included. A long hold of a pen maximises both.
    assert ours == standard
    if kind is None:
        probe(desk)


class Display:
    """The scale of the one display, changed the way the Settings page does it. The runner is thrown away after this."""

    def __init__(self, user):
        self.user = user
        paths, modes = w.UINT(16), w.UINT(32)
        path, mode = (ct.c_uint32 * (18 * 16))(), (ct.c_uint32 * (16 * 32))()
        assert user.QueryDisplayConfig(2, ct.byref(paths), path, ct.byref(modes), mode, None) == 0
        self.source = path[0], path[1], path[2]  # Adapter LUID and source number.
        self.scales()

    def scales(self):
        """The scales this display offers at its size, in percent."""
        info = (ct.c_int32 * 8)(-3, 32, *(ct.c_int32(n).value for n in self.source))
        assert self.user.DisplayConfigGetDeviceInfo(info) == 0
        self.least = info[5]
        return SCALES[:info[7] - info[5] + 1]

    def scale(self, percent):
        info = (ct.c_int32 * 6)(-4, 24, *(ct.c_int32(n).value for n in self.source),
                                SCALES.index(percent) + self.least)
        assert self.user.DisplayConfigSetDeviceInfo(info) == 0, percent

    def largest(self):
        """The most pixels the display has, up to 3840 by 2160, which is enough for every scale to 300 percent."""
        mode, best, index = (ct.c_uint16 * 110)(), None, 0
        mode[34] = 220
        while self.user.EnumDisplaySettingsW(None, index, mode):
            size = mode[86] | mode[87] << 16, mode[88] | mode[89] << 16
            if size[0] <= 3840 and size[1] <= 2160 and (best is None or size[0] * size[1] > best[0][0] * best[0][1]):
                best = size, bytes(mode)
            index += 1
        chosen = (ct.c_char * 220).from_buffer_copy(best[1])
        assert self.user.ChangeDisplaySettingsW(chosen, 0) == 0, best[0]
        time.sleep(1)
        return best[0]


def scale_changes(desk):
    """Every scale the display offers reaches the open window: its size, the caption and the first row follow."""
    user, window = desk.user, desk.window
    display = Display(user)
    print('  the display offers', display.scales(), flush=True)
    print('  and at', display.largest(), display.scales(), flush=True)
    offered = display.scales()
    desk.sure(user.SetWindowPos(window, None, 8, 8, 0, 0, 0x15))  # Room for the largest scale. Keep size and order.
    above = lambda: desk.sure(user.SetWindowPos(window, w.HWND(-1), 0, 0, 0, 0, 0x13))  # Over what opens meanwhile.
    for percent in (*offered[1:], *offered[-2::-1], offered[-1], 125, 100):
        print(f'  to {percent}%', flush=True)
        display.scale(percent)
        desk.front()
        above()
        dpi = 96 * percent // 100
        wait_for(lambda: user.GetDpiForWindow(window) == dpi, f'no change to {percent}%', 10)
        seen, end = [], time.monotonic() + 1
        while time.monotonic() < end:
            client = w.RECT()
            desk.sure(user.GetClientRect(window, ct.byref(client)))
            now = client.right, client.bottom, desk.place()
            if now not in seen:
                seen.append(now)
            time.sleep(.01)
        print('  sizes:', seen, flush=True)
        assert (client.right, client.bottom) == tuple((v * dpi + 48) // 96 for v in (320, 481)), \
            (percent, client.right, client.bottom)

        def hit(x, y):
            point = desk.screen(x, y)
            return user.SendMessageW(window, 0x84, 0, point[1] << 16 | point[0] & 0xffff)

        row = [hit(x, 16) for x in (24, 112, 205, 251, 297)]
        assert row == [3, 2, 8, 9, 20], (percent, row)
        assert [hit(112, y) for y in (31, 32)] == [2, 1], percent  # The caption ends at 32.

        def lit(x, y, at, inside):
            """Whether the pointer at one point lights the button at another."""
            screen = w.HDC(user.GetDC(None))
            try:
                look = desk.screen(*at)
                desk.mouse(*desk.screen(160, 90))
                seen = []
                while len(seen) < 25 or len(set(seen[-25:])) > 1:  # At rest for half a second.
                    assert len(seen) < 250, 'the button does not come to rest'
                    seen.append(ct.windll.gdi32.GetPixel(screen, *look))
                    time.sleep(.02)
                desk.mouse(*desk.screen(x, y))
                end = time.monotonic() + (2 if inside else .4)
                while time.monotonic() < end:
                    if ct.windll.gdi32.GetPixel(screen, *look) != seen[-1]:
                        return True
                    time.sleep(.02)
                return False
            finally:
                user.ReleaseDC(None, screen)

        for at, points in (((8, 52), ((5, 36, True), (43, 68, True), (46, 52, False), (24, 72, False))),
                           ((280, 52), ((277, 36, True), (315, 68, True), (274, 52, False)))):
            for x, y, inside in points:
                assert lit(x, y, at, inside) == inside, (percent, x, y, inside)
        print(f'  {percent}% ok', flush=True)


def walk(desk, name, kind, scales):
    """Every step runs, so that one failure does not hide another. Returns the names of those that failed."""
    def tap(x, y):
        desk.contact(kind, x, y, DOWN)
        desk.contact(kind, x, y, UP)

    press = desk.click if kind is None else tap

    def keep():
        value = desk.value()
        assert value == '123', f'the title bar changed the calculation to {value}'
        desk.key(ord('4'))
        assert desk.value() == '1234', 'typing did not go on'

    def close():
        press(*desk.screen(297, 16))
        assert desk.app.wait(10) == 0

    for key in b'123':
        desk.key(key)
    assert desk.value() == '123'
    steps = [('drag and cancel', lambda: drag(desk, kind)), ('buttons', lambda: buttons(desk, press)),
             ('system menu', lambda: system_menu(desk, press)), ('snap choices', lambda: snap(desk, kind)),
             ('calculation', keep)]
    if scales:
        steps = [('scale changes', lambda: scale_changes(desk)), ('calculation', keep)]
    failed = []
    for step, act in (*steps, ('close', close)):
        try:
            desk.front()
            act()
            print(name, step, 'ok', flush=True)
        except Exception:
            failed.append(f'{name} {step}')
            traceback.print_exc()
            print('  in front:', windows(desk.user).get(desk.user.GetForegroundWindow()), file=sys.stderr)
            sys.stderr.flush()
    return failed


def check(program, scales):
    """One walk for each device, or one through the scales of the display."""
    failed = []
    faulthandler.dump_traceback_later(300, exit=True)
    for name, kind in (('mouse', None),) if scales else (('touch', TOUCH), ('pen', PEN), ('mouse', None)):
        desk = Desk(program)
        try:
            failed += walk(desk, name, kind, scales)
        except Exception:
            failed.append(name)
            traceback.print_exc()
        finally:
            desk.end()
    if failed:
        raise SystemExit(f'FAILED: {", ".join(failed)}')
    print('NATIVE INPUT OK', flush=True)


if __name__ == '__main__':
    if not hosted(os.environ, os.name):
        print('REFUSED: this needs a hosted GitHub Windows runner')
        raise SystemExit(REFUSED)
    check(sys.argv[1], 'scales' in sys.argv[2:])
