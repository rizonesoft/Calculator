"""Compare captures on real 100% and 150% monitors. Run from WSL with Windows Python and pywin32."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile

PAGES = ('standard', 'scientific', 'programmer', 'date-calculation', 'add-to-a-date',
         'converter', 'settings', 'keep-on-top')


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

    def run(dpi, program, *args):
        # CW_USEDEFAULT uses STARTF_USEPOSITION. Only inspect windows of this test process.
        info = win32process.STARTUPINFO()
        info.dwFlags = 4
        info.dwX, info.dwY = monitors[dpi]
        command = subprocess.list2cmdline([str(build / program), *args])
        process, thread, pid, _ = win32process.CreateProcess(None, command, None, None, False, 0, None, None, info)
        seen = set()

        def watch(hwnd, unused):
            if win32process.GetWindowThreadProcessId(hwnd)[1] == pid and win32gui.IsWindowVisible(hwnd):
                seen.add(user.GetDpiForWindow(hwnd))

        while win32event.WaitForSingleObject(process, 20) == win32event.WAIT_TIMEOUT:
            if program == 'standard-tests.exe':
                win32gui.EnumWindows(watch, None)
        if win32process.GetExitCodeProcess(process):
            raise RuntimeError(command)
        return seen

    frames = {}
    for dpi in (96, 144):
        seen = run(dpi, 'standard-tests.exe', '--live-pages')
        if seen != {dpi}:
            raise RuntimeError(f'Expected {dpi} DPI, observed {seen}')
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
