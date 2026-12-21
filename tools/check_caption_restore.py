"""Run the required minimum and user-size restore walks on the SDK private desktop."""
import os
import sys
import subprocess

from check_native import ROOT, launch, windows_path


def walk():
    python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
    errors = []
    for mode in ('--minimum', '--resized'):
        try:
            launch([python, '-I', windows_path(ROOT / 'tests' / 'capture_switch.py'),
                    windows_path(ROOT / 'build' / 'linux' / 'Calculator.exe'), mode], True, 15)
        except (ValueError, OSError, subprocess.SubprocessError) as error:
            errors.append(f'{mode}: {error}')
    return errors


if __name__ == '__main__':
    errors = walk()
    if errors:
        raise SystemExit('\n'.join(errors))
    print('Minimum and resized caption restore passed')
