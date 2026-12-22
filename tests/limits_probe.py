"""Measure one real Calculator window on an SDK private desktop and write the numbers as JSON."""
import ctypes as ct
from ctypes import wintypes as w
import json
import os
import statistics
import subprocess
import sys
import time
import zlib

MOVE, DOWN, UP, CHAR, KEY = 0x200, 0x201, 0x202, 0x102, 0x100
DIGITS = [(x, y) for y in (300, 345, 390) for x in (45, 120, 200)]
READOUT = (0, 72, 320, 82)
ROUND = 27
ANSWER = 5  # seconds a window may take for one message before it counts as stopped


class Memory(ct.Structure):
    _fields_ = [('size', w.DWORD), ('faults', w.DWORD),
                *((name, ct.c_size_t) for name in ('peak', 'working', 'peak_paged', 'paged', 'peak_nonpaged',
                                                   'nonpaged', 'pagefile', 'peak_pagefile', 'private'))]


class Probe:
    def __init__(self, command):
        self.user, self.kernel = ct.windll.user32, ct.windll.kernel32
        self.user.SetProcessDpiAwarenessContext(ct.c_void_p(-4))
        self.user.FindWindowW.restype = w.HWND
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
        start = time.perf_counter()
        self.app = subprocess.Popen(command)
        self.handle = w.HANDLE(int(self.app._handle))
        try:
            while not self.shown():
                if self.app.poll() is not None or time.perf_counter() - start > 10:
                    raise AssertionError('Calculator did not show its keys')
                time.sleep(.002)
        except BaseException:
            self.close()
            raise
        self.start_ms = (time.perf_counter() - start) * 1000

    def shown(self):
        """The first picture is there once a key can be told from the background beside it."""
        self.window, pid = w.HWND(self.user.FindWindowW(None, 'Calculator')), w.DWORD()
        self.user.GetWindowThreadProcessId(self.window, ct.byref(pid))
        if pid.value != self.app.pid or not self.user.IsWindowVisible(self.window):
            return False
        self.dpi = self.user.GetDpiForWindow(self.window)
        return len(set(self.pixels(0, 300, 45, 1))) > 1

    def pixels(self, x, y, width, height):
        """What the window shows there now, in 96ths of an inch."""
        x, y, width, height = ((v * self.dpi + 48) // 96 for v in (x, y, width, height))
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

    def at(self, x, y):
        return (y * self.dpi + 48) // 96 << 16 | (x * self.dpi + 48) // 96

    def send(self, message, key=0, position=0):
        if not self.user.SendMessageTimeoutW(self.window, message, key, position, 2, ANSWER * 1000, None):
            raise AssertionError('Calculator stopped answering')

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
        assert self.user.UpdateWindow(self.window)
        self.send(0)

    def timed(self, name, message, key, position, area=None):
        """The time until the picture that shows this input is finished. Its area has to look different then."""
        self.settle()
        before = area and self.look(area)
        start = time.perf_counter()
        self.send(message, key, position)
        self.settle()
        spent = (time.perf_counter() - start) * 1000
        if area and self.look(area) == before:
            raise AssertionError(f'the {name} did not show')
        return spent

    def seconds(self):
        times = [w.FILETIME() for _ in range(4)]
        assert self.kernel.GetProcessTimes(self.handle, *map(ct.byref, times))
        return sum(t.dwHighDateTime << 32 | t.dwLowDateTime for t in times[2:]) / 1e7

    def resources(self):
        self.settle()
        memory, handles = Memory(ct.sizeof(Memory)), w.DWORD()
        assert ct.windll.psapi.GetProcessMemoryInfo(self.handle, ct.byref(memory), ct.sizeof(memory))
        assert self.kernel.GetProcessHandleCount(self.handle, ct.byref(handles))
        return dict(private_bytes=memory.private, handles=handles.value,
                    gdi=self.user.GetGuiResources(self.handle, 0), user=self.user.GetGuiResources(self.handle, 1))

    def act(self, count):
        """A person's sums: each action is a click, or a typed character, with the pointer moving between."""
        keys = [self.at(*DIGITS[0]), self.at(275, 390), self.at(*DIGITS[4]), self.at(275, 435)]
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


def idle(probe, seconds):
    """Windows counts in ticks of 15.6 ms and now and then charges one for a message of its own, so the middle of three
    spans counts. Two spans without any work decide it at once."""
    time.sleep(1)
    spans = []
    while len(spans) < 3 and spans.count(0) < 2:
        before = probe.seconds()
        time.sleep(seconds)
        spans.append(round((probe.seconds() - before) * 1000, 1))
    return sorted(spans)[1]


def picture(probe):
    """Each kind of input by the median of its samples: one busy moment of the computer is not a slow program."""
    samples = dict(hover=[], press=[], digit=[], operator=[])
    plus = probe.at(275, 390)
    for i in range(ROUND):
        x, y = DIGITS[i % 9]
        key = probe.at(x, y)
        # On a private desktop Windows takes the hover away before it is drawn, so its look is not read back.
        samples['hover'].append(probe.timed('hover', MOVE, 0, key))
        samples['press'].append(probe.timed('press', DOWN, 1, key, (x - 10, y - 10, 20, 20)))
        samples['digit'].append(probe.timed('digit', UP, 0, key, READOUT))
        probe.send(MOVE, 0, plus)
        probe.send(DOWN, 1, plus)
        samples['operator'].append(probe.timed('operator', UP, 0, plus, READOUT))
    assert all(len(times) == ROUND for times in samples.values())
    return {f'{name}_ms': round(statistics.median(times), 1) for name, times in samples.items()}


def measure(command, what):
    found = {}
    if 'start' in what:
        starts = []
        for _ in range(5):
            probe = Probe(command)
            starts.append(probe.start_ms)
            probe.close()
        found['start_ms'] = round(statistics.median(starts), 1)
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


if __name__ == '__main__':
    if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
        raise SystemExit('Run through test_limits.py on a private desktop')
    out, what, *command = sys.argv[1:]
    result = {**measure(command, what.split(',')), 'done': what}
    with open(out, 'x', encoding='utf-8') as stream:
        json.dump(result, stream)
