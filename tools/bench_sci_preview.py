"""Repeatable 10-expression Scientific live-preview latency benchmark.

Runs the exact 10-expression corpus on Calculator (standard-tests.exe --controls)
and compares with Qalculate! (qalc -t in DEG mode) when qalc is installed on PATH.
"""
import os
import re
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from check_native import sdk_tools, windows_path
CORPUS = [
    "2+3",
    "10*20+5",
    "sin(30)+cos(60)",
    "sqrt(144)+2^8",
    "50%+1.5",
    "6!/120",
    "log(1000)+ln(1)",
    "3.14159*2",
    "(12+8)*(9-4)",
    "1000/8",
]


def run_calculator():
    build = ROOT / os.environ.get("IMPOSSIBLE_BUILD", "build/linux") / "standard-tests.exe"
    if not build.exists():
        raise SystemExit(f"missing {build}; build first with ../SDK/tools/app_build.py")
    if os.name == "nt":
        cmd = [str(build), "--controls"]
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=180)
        out = proc.stdout or ""
    else:
        python = os.environ.get("WINDOWS_PYTHON", "python.exe")
        with tempfile.TemporaryDirectory() as temp:
            started = Path(temp) / "started"
            cmd = [
                python, "-I", "-B", windows_path(ROOT / "tools/windows_capture.py"), "180",
                windows_path(started), windows_path(sdk_tools()), windows_path(build), "--controls",
            ]
            proc = subprocess.Popen(
                cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                text=True, start_new_session=True,
            )
            chunks = []
            try:
                reader = threading.Thread(target=lambda: chunks.append(proc.stdout.read()), daemon=True)
                reader.start()
                proc.wait(timeout=210)
                reader.join(timeout=5)
                out = "".join(chunks)
            finally:
                if proc.stdin is not None and not proc.stdin.closed:
                    proc.stdin.close()
                if proc.poll() is None:
                    os.killpg(proc.pid, signal.SIGKILL)
                    proc.wait()
    if proc.returncode != 0:
        raise SystemExit(f"standard-tests.exe --controls exited {proc.returncode}:\n{out}")
    m = re.search(r"sci preview corpus \(10 exprs\): median_ms=(\d+) max_ms=(\d+)", out)
    if not m:
        raise SystemExit(f"benchmark line not found in standard-tests output:\n{out}")
    return int(m.group(1)), int(m.group(2))


def run_qalculate(qalc_bin):
    dts = []
    for expr in CORPUS:
        t0 = time.monotonic()
        subprocess.run(
            [qalc_bin, "-t", "-s", "angle deg", expr],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
            check=True,
            timeout=10,
        )
        dts.append((time.monotonic() - t0) * 1000.0)
    return statistics.median(dts), max(dts)


def main():
    calc_med, calc_max = run_calculator()
    print(f"Calculator (10 exprs, event-to-painted): median_ms={calc_med} max_ms={calc_max} (budget <100ms)")
    if calc_max >= 100:
        raise SystemExit(f"FAIL: Calculator worst-case {calc_max} ms >= 100 ms budget")
    qalc_bin = shutil.which("qalc")
    if qalc_bin:
        q_med, q_max = run_qalculate(qalc_bin)
        print(f"Qalculate! ({qalc_bin}, 10 exprs, qalc -t): median_ms={q_med:.1f} max_ms={q_max:.1f}")
    else:
        print("Qalculate! (qalc): unavailable on this host (not installed); comparative speed not claimed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
