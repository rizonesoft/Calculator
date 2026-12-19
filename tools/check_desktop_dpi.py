"""Compare captures on real 100% and 150% monitors. Run from WSL with Windows Python and pywin32."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PAGES = ('standard', 'scientific', 'programmer', 'date-calculation', 'add-to-a-date',
         'converter', 'settings', 'keep-on-top')


ROUTE = ('standard', 'standard', 'scientific', 'programmer', 'date-calculation', 'add-to-a-date',
         'date-calculation', 'converter', 'settings', 'keep-on-top', 'standard')


def test_minimum(hwnd, dpi, page, size):
    import win32con
    import win32gui

    expected = tuple((n * dpi + 48) // 96 for n in size)
    left, top, right, bottom = win32gui.GetWindowRect(hwnd)
    width, height = right - left, bottom - top
    flags = win32con.SWP_NOMOVE | win32con.SWP_NOZORDER | win32con.SWP_NOACTIVATE
    for dx, dy in ((1, 0), (0, 1), (64, 64)):
        win32gui.SetWindowPos(hwnd, 0, 0, 0, width - dx, height - dy, flags)
        actual = win32gui.GetClientRect(hwnd)[2:]
        if actual != expected:
            raise RuntimeError(f'{page} at {dpi} DPI after shrinking by {dx},{dy}: {actual} expected {expected}')


def desktop(build):
    import ctypes
    import win32api
    import win32event
    import win32gui
    import win32process

    user = ctypes.windll.user32
    if not user.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)):
        raise ctypes.WinError()
    monitors = {}
    for handle, _, (left, top, right, bottom) in win32api.EnumDisplayMonitors():
        x, y = ctypes.c_uint(), ctypes.c_uint()
        if ctypes.windll.shcore.GetDpiForMonitor(ctypes.c_void_p(int(handle)), 0, ctypes.byref(x), ctypes.byref(y)):
            raise RuntimeError('Could not measure monitor DPI')
        monitors[x.value] = (left + 40, top + 40)
    if not {96, 144} <= monitors.keys():
        raise SystemExit(f'Need 96 and 144 DPI monitors, found {sorted(monitors)}')

    layout = json.loads((Path(__file__).resolve().parents[1] / 'design/layout.json').read_text(encoding='utf-8'))

    def run(dpi, program, *args, scratch=None):
        # CW_USEDEFAULT uses STARTF_USEPOSITION. Only inspect windows of this test process.
        info = win32process.STARTUPINFO()
        info.dwFlags = 4
        info.dwX, info.dwY = monitors[dpi]
        command = subprocess.list2cmdline([str(build / program), *args])
        process, thread, pid, _ = win32process.CreateProcess(None, command, None, None, False, 0, None, scratch, info)
        seen = []

        def watch(hwnd, unused):
            if win32process.GetWindowThreadProcessId(hwnd)[1] == pid and win32gui.IsWindowVisible(hwnd):
                marker = Path(scratch) / 'ready'
                if not marker.exists():
                    return
                page = marker.read_text(encoding='ascii')
                if page != ROUTE[len(seen)] or user.GetDpiForWindow(hwnd) != dpi:
                    raise RuntimeError(f'Unexpected page or DPI at step {len(seen)}: {page}, expected {dpi} DPI')
                test_minimum(hwnd, dpi, page, layout[page]['size'])
                seen.append(page)
                marker.unlink()

        try:
            while win32event.WaitForSingleObject(process, 20) == win32event.WAIT_TIMEOUT:
                if scratch:
                    win32gui.EnumWindows(watch, None)
        except BaseException:
            # Let the bounded fixture exit and release its working folder before cleanup.
            win32event.WaitForSingleObject(process, 8000)
            raise
        if win32process.GetExitCodeProcess(process):
            raise RuntimeError(command)
        return seen

    frames = {}
    for dpi in (96, 144):
        with tempfile.TemporaryDirectory(prefix='calculator sizing ') as scratch:
            seen = run(dpi, 'standard-tests.exe', '--track-pages', scratch=scratch)
        if tuple(seen) != ROUTE:
            raise RuntimeError(f'Incomplete resize route at {dpi} DPI: {seen}')
        print(f'{dpi} DPI: {len(seen) * 3} undersized resizes constrained across {len(seen)} steps')
        for page in PAGES:
            for theme in ('dark', 'light'):
                with tempfile.TemporaryDirectory(prefix='calculator desktop ') as tmp:
                    out = Path(tmp) / 'pair'
                    run(dpi, 'Calculator-capture.exe', '--design-state', page, '--theme', theme, '--out', str(out))
                    pair = {f.name: f.read_bytes() for f in out.iterdir()}
                    if set(pair) != {f'{page}-{theme}.png', 'layout.json'} or frames.setdefault((page, theme), pair) != pair:
                        raise RuntimeError(f'Capture mismatch for {page} {theme} at {dpi} DPI')
    print(f'Live windows at 96 and 144 DPI, {len(frames)} identical PNG and JSON pairs')


if __name__ == '__main__':
    if os.name == 'nt' and sys.argv[1:2] == ['--worker']:
        if os.environ.get('IMPOSSIBLE_PRIVATE_DESKTOP_ACTIVE') != '1':
            raise SystemExit('The DPI worker needs an SDK private desktop')
        desktop(Path(sys.argv[2]))
    else:
        from check_native import launch, windows_path
        root = Path(__file__).resolve().parents[1]
        build = Path(sys.argv[1] if len(sys.argv) > 1 else os.getenv('IMPOSSIBLE_BUILD', root / 'build/linux'))
        python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
        launch([python, '-I', windows_path(Path(__file__).resolve()), '--worker',
                windows_path(build.resolve())], True, 120)
