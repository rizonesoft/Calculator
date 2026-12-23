"""Measure one real Calculator window on an SDK private desktop and write the numbers as JSON."""
import ctypes as ct
from ctypes import wintypes as w
import json
import os
import statistics
import subprocess
import sys
import threading
import time
import zlib

MOVE, DOWN, UP, CHAR, KEY = 0x200, 0x201, 0x202, 0x102, 0x100
DIGITS = [(x, y) for y in (300, 345, 390) for x in (45, 120, 200)]
COLUMNS, ROWS = (45, 122, 198, 275), (217, 264, 311, 358, 405, 452)
READOUT, RESULT, PLUS = (0, 72, 320, 82), (0, 96, 320, 58), (236, 379, 80, 49)
ROUND = 27
# Seconds that a window may take to show, or for one message or picture, before it counts as stopped. No speed limit:
# a busy computer has held every window at once for more than 5, without any of them doing work.
ANSWER = 15


class Memory(ct.Structure):
    _fields_ = [('size', w.DWORD), ('faults', w.DWORD),
                *((name, ct.c_size_t) for name in ('peak', 'working', 'peak_paged', 'paged', 'peak_nonpaged',
                                                   'nonpaged', 'pagefile', 'peak_pagefile', 'private'))]


def ticks(call, *before):
    """The times that Windows gives, in units of 100 ns."""
    times = [w.FILETIME() for _ in range(3 if not before else 4)]
    assert call(*before, *map(ct.byref, times)), 'the times could not be read'
    return [time.dwHighDateTime << 32 | time.dwLowDateTime for time in times]


def start_time(clock, work, spare):
    """The milliseconds that a start counts for. On a busy computer the clock shows how long the program waited for a
    processor, up to ten times its own work. So with less than half of the processor spare its work counts."""
    return clock if spare >= .5 else work


class Probe:
    def __init__(self, command):
        self.user, self.kernel = ct.windll.user32, ct.windll.kernel32
        self.user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
        self.user.FindWindowW.restype = w.HWND
        self.user.SendMessageW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM]
        self.user.SendMessageW.restype = ct.c_ssize_t
        self.user.SendMessageTimeoutW.argtypes = [w.HWND, w.UINT, w.WPARAM, w.LPARAM, w.UINT, w.UINT, ct.c_void_p]
        self.user.GetDC.argtypes, self.user.GetDC.restype = [w.HWND], w.HDC
        self.user.ReleaseDC.argtypes = [w.HWND, w.HDC]
        gdi = self.gdi = ct.windll.gdi32
        gdi.CreateCompatibleDC.argtypes, gdi.CreateCompatibleDC.restype = [w.HDC], w.HDC
        gdi.CreateCompatibleBitmap.argtypes, gdi.CreateCompatibleBitmap.restype = [w.HDC, ct.c_int, ct.c_int], w.HBITMAP
        gdi.SelectObject.argtypes, gdi.SelectObject.restype = [w.HDC, w.HGDIOBJ], w.HGDIOBJ
        gdi.BitBlt.argtypes = [w.HDC, *[ct.c_int] * 4, w.HDC, ct.c_int, ct.c_int, w.DWORD]
        gdi.GetBitmapBits.argtypes = [w.HBITMAP, w.LONG, ct.c_void_p]
        gdi.DeleteObject.argtypes, gdi.DeleteDC.argtypes = [w.HGDIOBJ], [w.HDC]
        begun = ticks(self.kernel.GetSystemTimes)
        start = time.perf_counter()
        self.app = subprocess.Popen(command)
        self.handle = w.HANDLE(int(self.app._handle))
        self.asked = self.stopped = self.dpi = None
        threading.Thread(target=self.watch, daemon=True).start()
        try:
            while not self.shown():
                if self.app.poll() is not None or time.perf_counter() - start > ANSWER:
                    raise AssertionError('Calculator did not show its keys')
                time.sleep(.002)
        except BaseException:
            self.close()
            raise
        clock = (time.perf_counter() - start) * 1000
        idle, kernel, user = (now - then for now, then in zip(ticks(self.kernel.GetSystemTimes), begun))
        self.start_ms = start_time(clock, self.seconds() * 1000, idle / (kernel + user))  # The kernel's holds the idle.
        self.keys(command[1:] == ['key'])
        self.keys(False)
        corner = None
        while corner != self.place(320, 481):  # Larger text makes the window grow after its first picture.
            corner = self.place(320, 481)
            self.settle()
            time.sleep(.05)

    def keys(self, shift):
        """Windows gives a new program the keys that are down elsewhere, and on a desktop of its own none comes up again.
        Shift alone makes Escape do nothing. So share the program's keys from here on, all of them up."""
        thread = self.user.GetWindowThreadProcessId(self.window, None)
        self.user.AttachThreadInput(self.kernel.GetCurrentThreadId(), thread, True)
        state = (ct.c_ubyte * 256)()
        state[0x10] = state[0xa0] = 0x80 if shift else 0
        assert self.user.SetKeyboardState(state), 'the keys could not be released'

    def shown(self):
        """The first picture is there once a key in every row and column has ink. A gradient alone has none."""
        self.window, pid = w.HWND(self.user.FindWindowW(None, 'Calculator')), w.DWORD()
        self.user.GetWindowThreadProcessId(self.window, ct.byref(pid))
        if pid.value != self.app.pid or not self.user.IsWindowVisible(self.window):
            return False
        if not self.dpi:  # Windows may open it partly below the screen, where nothing can be read.
            self.user.SetWindowPos(self.window, None, 0, 0, 0, 0, 0x4015)  # and do not wait for it
        self.dpi = self.user.GetDpiForWindow(self.window)
        # Before its first picture a window shows whatever stood there, perhaps the keys of another one. Once nothing
        # waits to be drawn and the program answers, the picture is its own.
        if self.user.GetUpdateRect(self.window, None, False):
            return False
        answers = self.user.SendMessageTimeoutW(self.window, 0, 0, 0, 0, 1000, ct.byref(ct.c_size_t()))
        return bool(answers) and self.inked()

    def inked(self):
        top, bottom = ROWS[0] - 20, ROWS[-1] + 20
        shown = self.pixels(0, top, 320, bottom - top)
        (left, start), (right, _) = self.place(0, top), self.place(320, top)
        width, half = right - left, 8 * self.dpi // 96
        for row, down in enumerate(ROWS):
            x, y = self.place(COLUMNS[row % 4], down)
            greens = [shown[(y - start + dy) * width + x - left + dx] >> 8 & 255
                      for dy in range(-half, half, 2) for dx in range(-half, half)]
            if max(greens) - min(greens) < 40:
                return False
        return True

    def place(self, x, y):
        """The pixel of a point of the usual page, in 96ths of an inch. Larger text makes the heading higher and the
        window with it, and the keys and numbers move down by as much."""
        client = w.RECT()
        assert self.user.GetClientRect(self.window, ct.byref(client)), 'the window has no size'
        down = max(0, round(client.bottom * 96 / self.dpi) - 481)
        return int(x * client.right / 320 + .5), int((y + down) * self.dpi / 96 + .5)

    def pixels(self, x, y, width, height):
        """What the window shows there now."""
        (x, y), (right, bottom) = self.place(x, y), self.place(x + width, y + height)
        width, height = right - x, bottom - y
        source = self.user.GetDC(self.window)
        target = self.gdi.CreateCompatibleDC(source)
        bitmap = self.gdi.CreateCompatibleBitmap(source, width, height)
        try:
            old = self.gdi.SelectObject(target, bitmap)
            assert self.gdi.BitBlt(target, 0, 0, width, height, source, x, y, 0xcc0020), 'the window could not be read'
            self.gdi.SelectObject(target, old)
            out = (ct.c_uint32 * (width * height))()
            assert self.gdi.GetBitmapBits(bitmap, ct.sizeof(out), out) == ct.sizeof(out), 'the window could not be read'
            return out
        finally:
            self.gdi.DeleteObject(bitmap)
            self.gdi.DeleteDC(target)
            self.user.ReleaseDC(self.window, source)

    def look(self, area):
        return zlib.crc32(self.pixels(*area))

    def close(self):
        if self.app.poll() is None:
            self.app.kill()
        self.app.wait()

    def watch(self):
        """End a program that takes too long over one message or picture. The call that waits for it then returns."""
        while self.app.poll() is None:
            asked = self.asked
            if asked and time.perf_counter() - asked > ANSWER:
                self.stopped = True
                self.app.kill()
            time.sleep(.25)

    def wait(self, call, *args):
        self.asked = time.perf_counter()
        answer = call(self.window, *args)
        self.asked = None
        if self.stopped:
            raise AssertionError('Calculator stopped answering')
        return answer

    def at(self, x, y):
        x, y = self.place(x, y)
        return y << 16 | x

    def send(self, message, key=0, position=0):
        self.wait(self.user.SendMessageW, message, key, position)

    def clear(self):
        self.send(KEY, 27)  # Escape is a key and no character.
        self.send(KEY + 1, 27)
        self.settle()

    def click(self, position):
        self.send(MOVE, 0, position)
        self.send(DOWN, 1, position)
        self.send(UP, 0, position)

    def settle(self):
        """Wait for the picture. The program may have begun to draw it by itself, so also wait until it answers."""
        self.send(0)
        assert self.wait(self.user.UpdateWindow), 'the window could not be drawn'
        self.send(0)

    def timed(self, name, message, key, position, area=None, right=None):
        """The time until Windows has let the program draw the picture that shows this input. Its area looks different
        then, and what has to look right does."""
        self.settle()
        before = area and self.look(area)
        start = time.perf_counter()
        self.send(message, key, position)
        while True:
            if not self.user.GetUpdateRect(self.window, None, False):
                self.send(0)  # The program answers once it has drawn.
                if (not area or self.look(area) != before) and (not right or self.look(right[0]) == right[1]):
                    return (time.perf_counter() - start) * 1000  # Only now is it known that a person sees it.
            if time.perf_counter() - start > ANSWER:
                raise AssertionError(f'the {name} did not show')

    def seconds(self):
        return sum(ticks(self.kernel.GetProcessTimes, self.handle)[2:]) / 1e7

    def resources(self):
        self.settle()
        memory, handles = Memory(ct.sizeof(Memory)), w.DWORD()
        assert ct.windll.psapi.GetProcessMemoryInfo(self.handle, ct.byref(memory), ct.sizeof(memory))
        assert self.kernel.GetProcessHandleCount(self.handle, ct.byref(handles))
        gdi, user = (self.user.GetGuiResources(self.handle, kind) for kind in (0, 1))
        # A window has some of each, so none means that Windows did not count them.
        assert gdi and user, 'Windows did not count the drawing objects'
        return dict(private_bytes=memory.private, handles=handles.value, gdi=gdi, user=user)

    def typed(self, text, area=RESULT):
        """The picture of what is typed and not worked out."""
        self.clear()
        for character in text:
            self.send(CHAR, ord(character))
        self.settle()
        return self.look(area)

    def act(self, count):
        """A person's sums: each action is a click, or a typed character, with the pointer moving between."""
        keys = [self.at(*DIGITS[0]), self.at(275, 390), self.at(*DIGITS[4]), self.at(275, 435)]
        sums = [self.typed('12'), self.typed('15')]  # 7 + 5 is clicked and 7 + 8 typed
        self.clear()
        empty = self.look(READOUT)
        for i in range(count):
            if i % 5 == 4:
                self.clear()
            elif i % 10 < 5:
                self.click(keys[i % 5])
            else:
                self.send(CHAR, ord('7+8='[i % 5]))
            self.settle()
            if (self.look(READOUT) == empty) != (i % 5 == 4):
                raise AssertionError(f'action {i % 10} did not show')
            if i % 5 == 3 and self.look(RESULT) != sums[i % 10 // 5]:
                raise AssertionError(f'the sum of action {i % 10} is wrong')


def idle(probe, seconds):
    """Windows counts in ticks of 15.6 ms and now and then charges one for a message of its own, so the middle of three
    spans counts. Two spans without any work decide it at once."""
    time.sleep(1)
    spans = []
    while len(spans) < 3 and spans.count(0) < 2:
        before = probe.seconds()
        time.sleep(seconds)
        spans.append((probe.seconds() - before) * 1000)
    return sorted(spans)[1]


def picture(probe):
    """Each kind of input by the median of its samples: one busy moment of the computer is not a slow program."""
    samples = dict(hover=[], press=[], digit=[], operator=[])
    plus = probe.at(275, 390)
    numbers = [probe.typed(digit) for digit in '789456123']
    ring = probe.typed('7+', PLUS)
    assert ring != probe.typed('7', PLUS), 'the waiting operator has no ring'
    probe.clear()
    for i in range(ROUND):
        x, y = DIGITS[i % 9]
        key = probe.at(x, y)
        # On a private desktop Windows takes the hover away before it is drawn, so its look is not read back.
        samples['hover'].append(probe.timed('hover', MOVE, 0, key))
        samples['press'].append(probe.timed('press', DOWN, 1, key, (x - 10, y - 10, 20, 20)))
        samples['digit'].append(probe.timed('digit', UP, 0, key, READOUT, (RESULT, numbers[i % 9])))
        probe.send(MOVE, 0, plus)
        probe.send(DOWN, 1, plus)
        samples['operator'].append(probe.timed('operator', UP, 0, plus, READOUT, (PLUS, ring)))
    assert all(len(times) == ROUND for times in samples.values())
    return {f'{name}_ms': statistics.median(times) for name, times in samples.items()}


def measure(command, what):
    found = {}
    if 'start' in what:
        starts = []
        for _ in range(5):
            probe = Probe(command)
            starts.append(probe.start_ms)
            probe.close()
        found['start_ms'] = statistics.median(starts)
    probe = Probe(command)
    try:
        found['dpi'] = probe.dpi
        if 'idle' in what:
            found['idle_cpu_ms'] = idle(probe, 10)
        if 'picture' in what:
            found.update(picture(probe))
        if 'resources' in what:
            probe.act(100)
            before = probe.resources()
            probe.act(900)
            after = probe.resources()
            found['private_bytes'] = after['private_bytes']
            found.update({f'{name}_growth': after[name] - before[name] for name in after})
    finally:
        probe.close()
    return found


def publish(out, result):
    """A file that cannot be written or closed ends the probe with an error, and then nobody reads its numbers."""
    with open(out, 'x', encoding='utf-8') as stream:
        json.dump(result, stream)


if __name__ == '__main__':
    if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
        raise SystemExit('Run through test_limits.py on a private desktop')
    out, what, *command = sys.argv[1:]
    began = time.perf_counter()
    try:
        result = {**measure(command, what.split(',')), 'done': what}
    except AssertionError as fault:  # The program is ended by now.
        result = {'fault': str(fault), 'seconds': time.perf_counter() - began}
    publish(out, result)
    sys.exit('fault' in result)
