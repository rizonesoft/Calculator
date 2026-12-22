"""Operate Calculator's title bar with real mouse, touch, pen and keyboard input. Hosted GitHub Windows runners only.

A private desktop receives no real input, and injected input on a person's own desktop could land in their work. So this
runs where nobody works, and refuses everywhere else before it opens a window.
"""
import contextlib
import ctypes as ct
from ctypes import wintypes as w
import faulthandler
import os
import subprocess
import sys
import threading
import time
import traceback

REFUSED = 77
HOSTED = {'CI': 'true', 'GITHUB_ACTIONS': 'true', 'RUNNER_ENVIRONMENT': 'github-hosted'}
TOUCH, PEN, KEYBOARD = 2, 3, 4  # The first two are Windows' numbers.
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


STARTED = []  # Every program this run starts, so that the watchdog can stop them too.


def start(command):
    STARTED.append(subprocess.Popen(command))
    return STARTED[-1]


def stop(program):
    if program.poll() is None:
        program.kill()
    program.wait()


def watchdog(seconds):
    """End a run that hangs, also inside a call to Windows, and leave none of its programs behind."""
    def over():
        try:
            print(f'STOPPED: no end after {seconds} seconds', file=sys.stderr, flush=True)
            faulthandler.dump_traceback()
            for program in STARTED:
                stop(program)
        finally:
            os._exit(1)

    timer = threading.Timer(seconds, over)
    timer.daemon = True
    timer.start()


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
        self.app = start([program])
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
        stop(self.app)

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

    def state(self, bit, thread=None):
        info = GuiThreadInfo(cbSize=ct.sizeof(GuiThreadInfo))
        self.sure(self.user.GetGUIThreadInfo(thread or self.thread, ct.byref(info)))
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

    def key(self, *keys, window=None):
        # Ctrl+C in the console that runs this job would end the job.
        assert self.user.GetForegroundWindow() == (window or self.window).value, 'the keys would go to another window'
        self.strike(*keys)

    def strike(self, *keys):
        """Keys for whatever is in front, which can be Windows itself."""
        for up, order in ((0, keys), (2, keys[::-1])):
            for key in order:
                event = Input(1, Either(key=Key(key, 0, up, 0, 0)))
                assert self.user.SendInput(1, ct.byref(event), ct.sizeof(event)) == 1
                time.sleep(.02)

    def contact(self, kind, x, y, flags):
        if flags == DOWN:  # A gesture of its own, not the second tap of a double tap.
            time.sleep(self.user.GetDoubleClickTime() / 1000 + .1)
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


def menu(desk, letter):
    """Choose a command of the system menu by its letter."""
    desk.key(0x12, 0x20)
    wait_for(lambda: desk.state(8), 'no system menu')
    time.sleep(.5)
    desk.key(ord(letter))


def maximise(desk, act):
    before = desk.place()
    act()
    wait_for(lambda: desk.user.IsZoomed(desk.window), 'it did not maximise')
    desk.user.ShowWindow(desk.window, 9)  # SW_RESTORE
    wait_for(lambda: desk.place() == before, f'restored elsewhere: {before}')


def restore(desk, act):
    before = desk.place()
    desk.user.ShowWindow(desk.window, 3)  # SW_MAXIMIZE
    wait_for(lambda: desk.user.IsZoomed(desk.window), 'it did not maximise')
    desk.front()
    act()
    wait_for(lambda: not desk.user.IsZoomed(desk.window), 'it did not restore')
    wait_for(lambda: desk.place() == before, f'restored elsewhere: {before}')


def restore_button(desk):
    """Where the maximise button is while the window fills the display."""
    dpi, client = desk.user.GetDpiForWindow(desk.window), w.RECT()
    desk.sure(desk.user.GetClientRect(desk.window, ct.byref(client)))
    return desk.screen(client.right * 96 // dpi - 69, 12)


def minimise(desk, act):
    user, window, before = desk.user, desk.window, desk.place()
    act()
    wait_for(lambda: user.IsIconic(window), 'it did not minimise')
    user.ShowWindow(window, 9)  # SW_RESTORE, as the taskbar does.
    wait_for(lambda: not user.IsIconic(window) and desk.place() == before, 'it did not come back in place')
    wait_for(lambda: user.GetForegroundWindow() == window.value, 'it did not come back to the front')


def opens(desk, window, keys):
    """Whether these keys open the system menu of the window. Escape puts it away again."""
    thread = desk.user.GetWindowThreadProcessId(window, None)
    desk.key(*keys, window=window)
    time.sleep(.5)
    opened = desk.state(8, thread)
    for _ in range(3):
        if desk.state(4, thread):
            desk.key(27, window=window)
            time.sleep(.5)
    assert not desk.state(4, thread), 'Escape did not close the system menu'
    return opened


def keyboard_menu(desk):
    """Alt+Space, alone and with Shift or Ctrl, does what it does in a standard window."""
    before = desk.place()
    every = ((0x12, 0x20), (0x10, 0x12, 0x20), (0x11, 0x12, 0x20))
    ours = [opens(desk, desk.window, keys) for keys in every]
    with standard_window(desk) as (window, _):
        desk.sure(desk.user.SetForegroundWindow(window))
        standard = [opens(desk, window, keys) for keys in every]
    print('  the system menu opens for Alt+Space, with Shift, with Ctrl:', ours, 'in a standard window:', standard, flush=True)
    desk.front()
    assert ours == standard and ours[0] and desk.place() == before


def ended(before, after, moved):
    """Whether a Move to the right ended as it should: the same window further along, or untouched when it was cancelled."""
    if not moved:
        return after == before
    along = after[0] - before[0]
    return along > 0 and after == (before[0] + along, before[1], before[2] + along, before[3])


def keyboard_move(desk):
    """Move in the system menu follows the arrow keys. Escape puts the window back and Enter leaves it."""
    before = desk.place()
    for end, moved in ((27, False), (13, True)):
        menu(desk, 'M')
        wait_for(desk.moving, 'Move did not start')
        time.sleep(.5)
        for _ in range(3):
            desk.key(0x27)
        desk.key(end)
        wait_for(lambda: not desk.moving(), 'Move did not end')
        after = desk.place()
        assert ended(before, after, moved), (before, after)


def escapes(desk, window, press, x, y):
    """Open the system menu with the icon at this point, and count the Escapes that end it."""
    thread = desk.user.GetWindowThreadProcessId(window, None)
    press(x, y)
    wait_for(lambda: desk.state(8, thread), 'the icon did not open the system menu')  # GUI_SYSTEMMENUMODE
    time.sleep(.5)
    assert desk.state(8, thread), 'the system menu closed on its own'
    for count in range(1, 4):
        desk.key(27, window=window)
        time.sleep(.5)
        if not desk.state(4, thread):  # GUI_INMENUMODE
            return count
    raise AssertionError('Escape did not close the system menu')


def system_menu(desk, press):
    """The icon opens the system menu, and Escape puts it away as it does for a standard window."""
    before = desk.place()
    ours = escapes(desk, desk.window, press, *desk.screen(24, 16))
    assert desk.place() == before
    with standard_window(desk) as (window, rect):
        desk.sure(desk.user.SetForegroundWindow(window))
        y = rect.top + 16
        icon = [x for x in range(rect.left, rect.right) if desk.user.SendMessageW(window, 0x84, 0, y << 16 | x & 0xffff) == 3]
        standard = escapes(desk, window, press, sum(icon) // len(icon), y)
    print('  Escapes that end the system menu:', ours, 'and of a standard window:', standard, flush=True)
    desk.front()
    assert ours == standard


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


@contextlib.contextmanager
def standard_window(desk):
    """A window whose title bar is all Windows' own, with its rectangle."""
    user = desk.user
    other = start([sys.executable, '-c', STANDARD_WINDOW])
    try:
        wait_for(lambda: user.IsWindowVisible(w.HWND(user.FindWindowW(None, 'Standard window'))), 'no standard window', 20)
        time.sleep(.5)
        window, rect = w.HWND(user.FindWindowW(None, 'Standard window')), w.RECT()
        desk.sure(user.GetWindowRect(window, ct.byref(rect)))
        yield window, rect
    finally:
        stop(other)


def choices(desk, window, kind, x, y):
    """What Windows opens over a maximise button that the pointer rests on, or that a finger or a pen holds, and whether
    the window is another size once the contact is cancelled."""
    def place():
        rect = w.RECT()
        desk.sure(desk.user.GetWindowRect(window, ct.byref(rect)))
        return rect.left, rect.top, rect.right, rect.bottom

    was = place()
    before = set(windows(desk.user))
    if kind == KEYBOARD:
        desk.key(0x5b, ord('Z'), window=window)
    elif kind is None:
        for step in range(-8, 1):  # The pointer comes over the button and rests there.
            desk.mouse(x + step, y)
            time.sleep(.03)
    else:
        desk.contact(kind, x, y, DOWN)
    seen, end = {}, time.monotonic() + (3 if kind in (None, KEYBOARD) else 7)  # A long hold is a gesture of its own.
    while time.monotonic() < end:
        if kind in (TOUCH, PEN):
            desk.contact(kind, x, y, MOVE)
        for other, what in windows(desk.user).items():
            name, (left, top, right, _) = what
            if other not in before and name not in CONSOLES and left <= x <= right and y - 16 <= top <= y + 160:  # Under the button.
                seen[other] = what
        time.sleep(.05)
    if kind in (TOUCH, PEN):
        desk.contact(kind, x, y, CANCEL)
    if kind == KEYBOARD:
        desk.strike(27)
    time.sleep(.5)
    now = place()
    if now != was:
        desk.user.ShowWindow(window, 9)  # SW_RESTORE
        time.sleep(.5)
    desk.mouse(*desk.screen(112, 16))
    wait_for(lambda: not set(seen) & set(windows(desk.user)), 'the snap choices stayed')
    return sorted({name for name, _ in seen.values()}), now != was


def snap(desk, kind):
    """Calculator's maximise button opens the same snap choices as the one of a standard window."""
    user, place = desk.user, desk.place()
    ours = choices(desk, desk.window, kind, *desk.screen(251, 16))
    assert desk.place() == place
    with standard_window(desk) as (window, rect):
        desk.sure(user.SetForegroundWindow(window))
        y = rect.top + 16
        button = [x for x in range(rect.left, rect.right) if user.SendMessageW(window, 0x84, 0, y << 16 | x & 0xffff) == 9]
        standard = choices(desk, window, kind, sum(button) // len(button), y)
    print('  over the maximise button:', ours, 'and of a standard window:', standard, flush=True)
    user.SetForegroundWindow(desk.window)
    wait_for(lambda: user.GetForegroundWindow() == desk.window.value, 'Calculator did not come back to the front')
    # Windows shows them to the mouse. The long hold of a pen maximises either window at times, so only a move by the mouse
    # or a finger counts as a difference.
    assert ours[0] == standard[0] and (kind == PEN or not (ours[1] or standard[1]))
    assert kind in (TOUCH, PEN) or ours[0], 'no snap choices'


class Display:
    """The virtual display that the workflow adds: 3840 by 2160 pixels, so that Windows offers every scale to 300 percent.
    The runner is thrown away after this."""

    def __init__(self, user):
        self.user = user
        paths, modes = w.UINT(16), w.UINT(32)
        path, mode = (ct.c_uint32 * (18 * 16))(), (ct.c_uint32 * (16 * 32))()
        assert user.QueryDisplayConfig(2, ct.byref(paths), path, ct.byref(modes), mode, None) == 0
        for at in range(0, 18 * paths.value, 18):
            self.source = path[at], path[at + 1], path[at + 2]  # Adapter LUID and source number.
            name = (ct.c_uint32 * 21)(1, 84, *self.source)
            assert user.DisplayConfigGetDeviceInfo(name) == 0
            self.name = ct.wstring_at(ct.addressof(name) + 20)
            print('  display:', self.name, self.maker(), flush=True)
            if self.maker() == 'Virtual Display Driver':
                break
        else:
            raise AssertionError('no virtual display')

    def maker(self):
        """What Windows calls the adapter of this display."""
        device, index = (ct.c_uint16 * 420)(840), 0  # The structure's size, then the name and what it is.
        while self.user.EnumDisplayDevicesW(None, index, device, 0):
            if ct.wstring_at(ct.addressof(device) + 4) == self.name:
                return ct.wstring_at(ct.addressof(device) + 68)
            index += 1
        return None

    def settle(self):
        """Give the display its place beside the other one and return its corner."""
        settings, width = (ct.c_uint16 * 110)(), self.user.GetSystemMetrics(0)
        settings[34], fields = 220, 0x20 | 0x80000 | 0x100000  # Place, width and height.
        settings[36], settings[37] = fields & 0xffff, fields >> 16
        settings[38], settings[86], settings[88] = width, 3840, 2160
        assert self.user.ChangeDisplaySettingsExW(self.name, settings, None, 1, None) == 0
        time.sleep(1)
        assert self.user.EnumDisplaySettingsW(self.name, -1, settings)
        assert (settings[38], settings[40], settings[86], settings[88]) == (width, 0, 3840, 2160), settings[:]
        return width, 0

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


def follows(desk, percent):
    """The size, the caption's regions and the first row are where this scale has them."""
    user, window, dpi = desk.user, desk.window, 96 * percent // 100
    client, sizes, began = w.RECT(), [], time.monotonic()

    def size():
        desk.sure(user.GetClientRect(window, ct.byref(client)))
        now = client.right, client.bottom, desk.place()
        if not sizes or now != sizes[-1][1:4]:  # With what decides the size: the least one, and the frame Windows reckons.
            least, frame = (w.LONG * 10)(), w.RECT()
            user.SendMessageW(window, 0x24, 0, least)  # WM_GETMINMAXINFO
            style, extra = (user.GetWindowLongW(window, index) for index in (-16, -20))
            user.AdjustWindowRectExForDpi(ct.byref(frame), style, False, extra, dpi)
            sizes.append((round(time.monotonic() - began, 2), *now, list(least[6:10]), (frame.left, frame.top, frame.right, frame.bottom)))
        return now[:2]

    wait_for(lambda: user.GetDpiForWindow(window) == dpi, f'no change to {percent}%', 10)
    expected = tuple((v * dpi + 48) // 96 for v in (320, 481))
    try:
        wait_for(lambda: size() == expected, f'another size at {percent}%')
    except AssertionError:
        print('  sizes:', sizes, flush=True)
        raise
    end = time.monotonic() + .5
    while time.monotonic() < end:
        size()
        time.sleep(.01)
    print('  sizes:', sizes, flush=True)
    assert size() == expected, percent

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


def scale_changes(desk):
    """Every scale to 300 percent reaches the open window, and so does a move between displays of different scale."""
    user, window = desk.user, desk.window
    display = Display(user)
    left, top = display.settle()
    offered = [percent for percent in display.scales() if percent <= 300]
    print('  the display offers', offered, flush=True)
    assert {100, 125, 150, 200, 300} <= set(offered)

    def move(x, y):  # Over what opens meanwhile.
        desk.sure(user.SetWindowPos(window, w.HWND(-1), x, y, 0, 0, 0x11))

    move(left + 40, top + 40)
    for percent in (*offered, *offered[-2::-1], 300, 125, 100):
        display.scale(percent)
        desk.front()
        follows(desk, percent)
    for percent in (125, 150, 200, 300):  # The other display stays at 100 percent.
        display.scale(percent)
        for place, expected in (((8, 8), 100), ((left + 40, top + 40), percent), ((8, 8), 100)):
            move(*place)
            desk.front()
            follows(desk, expected)
        print(f'  between 100% and {percent}% ok', flush=True)


DEVICES = {'touch': TOUCH, 'pen': PEN, 'mouse': None, 'keyboard': KEYBOARD}
OPERATIONS = ('drag and cancel', 'minimise', 'maximise', 'restore', 'system menu', 'snap choices', 'calculation', 'close')


def gone(desk, act):
    act()
    assert desk.app.wait(10) == 0


def keep(desk):
    """What was typed before the walk is still there, and typing goes on."""
    value = desk.value()
    assert value == '123', f'the title bar changed the calculation to {value}'
    desk.key(ord('4'))
    assert desk.value() == '1234', 'typing did not go on'


def pointed(kind):
    """The operations with a mouse, a finger or a pen."""
    def press(desk, x, y):
        if kind is None:
            return desk.click(x, y)
        desk.contact(kind, x, y, DOWN)
        time.sleep(.07)  # With the pause in contact, the tenth of a second of a person's tap.
        desk.contact(kind, x, y, UP)

    def button(x):
        return lambda desk: press(desk, *desk.screen(x, 16))

    return {
        'drag and cancel': lambda desk: drag(desk, kind),
        'minimise': lambda desk: minimise(desk, lambda: button(205)(desk)),
        'maximise': lambda desk: maximise(desk, lambda: button(251)(desk)),
        'restore': lambda desk: restore(desk, lambda: press(desk, *restore_button(desk))),
        'system menu': lambda desk: system_menu(desk, lambda x, y: press(desk, x, y)),
        'snap choices': lambda desk: snap(desk, kind),
        'calculation': keep,
        'close': lambda desk: gone(desk, lambda: button(297)(desk)),
    }


def table():
    """What each device does for each operation. A pair that is missing fails the run and test_native_input.py."""
    keyboard = {
        'drag and cancel': keyboard_move,
        'minimise': lambda desk: minimise(desk, lambda: menu(desk, 'N')),
        'maximise': lambda desk: maximise(desk, lambda: menu(desk, 'X')),
        'restore': lambda desk: restore(desk, lambda: menu(desk, 'R')),
        'system menu': keyboard_menu,
        'snap choices': lambda desk: snap(desk, KEYBOARD),
        'calculation': keep,
        'close': lambda desk: gone(desk, lambda: menu(desk, 'C')),
    }
    return {name: keyboard if kind == KEYBOARD else pointed(kind) for name, kind in DEVICES.items()}


def missing(done):
    return sorted({(name, step) for name in DEVICES for step in OPERATIONS} - set(done))


def walk(desk, name, steps):
    """Every step runs, so that one failure does not hide another. Returns the names of the steps that passed."""
    for key in b'123':
        desk.key(key)
    assert desk.value() == '123'
    passed = []
    for step, act in steps:
        try:
            desk.front()
            act(desk)
            passed.append((name, step))
            print(name, step, 'ok', flush=True)
        except Exception:
            traceback.print_exc()
            print('  in front:', windows(desk.user).get(desk.user.GetForegroundWindow()), file=sys.stderr)
            sys.stderr.flush()
    return passed


def check(program, scales):
    """One walk for each device through every operation, or one through the scales of the display."""
    watchdog(720 if scales else 420)
    if scales:
        walks = {'scales': [('scale changes', scale_changes), ('calculation', keep),
                            ('close with Alt+F4', lambda desk: gone(desk, lambda: desk.key(0x12, 0x73)))]}
    else:
        walks = {name: [(step, acts[step]) for step in OPERATIONS] for name, acts in table().items()}
    passed = []
    for name, steps in walks.items():
        desk = Desk(program)
        try:
            passed += walk(desk, name, steps)
        except Exception:
            traceback.print_exc()
        finally:
            desk.end()
    failed = [('scales', step) for step, _ in walks['scales'] if ('scales', step) not in passed] if scales else missing(passed)
    if failed:
        raise SystemExit('FAILED: ' + ', '.join(' '.join(pair) for pair in failed))
    print('NATIVE INPUT OK', flush=True)


if __name__ == '__main__':
    if not hosted(os.environ, os.name):
        print('REFUSED: this needs a hosted GitHub Windows runner')
        raise SystemExit(REFUSED)
    check(sys.argv[1], 'scales' in sys.argv[2:])
