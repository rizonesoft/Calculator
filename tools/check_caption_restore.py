"""Run the required minimum and user-size restore walks on the SDK private desktop."""
import os
import sys

from check_native import ROOT, launch, windows_path

if __name__ == '__main__':
    python = sys.executable if os.name == 'nt' else os.getenv('WINDOWS_PYTHON', 'python.exe')
    errors = []
    for mode in ('--minimum', '--resized'):
        try:
            launch([python, '-I', windows_path(ROOT / 'tests' / 'capture_switch.py'),
                    windows_path(ROOT / 'build' / 'linux' / 'Calculator.exe'), mode], True, 15)
        except (ValueError, TimeoutError) as error:
            errors.append(f'{mode}: {error}')
    if errors:
        raise SystemExit('\n'.join(errors))
    print('Minimum and resized caption restore passed')
