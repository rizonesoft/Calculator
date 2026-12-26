"""Repeatable 10-expression Scientific live-preview latency benchmark.

Measures both Calculator's full UI event-to-painted interval (<100 ms budget)
and its running-process engine-only sci_preview interval (microseconds) on the
exact 10-expression corpus, and compares with a single persistent interactive
Qalculate! session (`qalc -t` with `set angle deg` and a warmup expression
before timing) when `qalc` is installed on PATH.

Scope and host limits:
- Inside scope on this host: repeatable 10-expression corpus timing both
  Calculator's running-process engine sci_preview (median_us/max_us) and full UI
  event-to-painted interval (median_ms/max_ms, <100 ms budget), plus the
  persistent interactive qalc harness (single process, set angle deg, warmup
  before timing, zero per-expression spawn bias) verified by
  tests/test_bench_sci_preview.py.
- Outside this unattended host's scope: (a) live qalc execution when qalc is
  not installed (apt-cache policy qalc reports Installed: (none); unattended
  runs cannot invoke sudo or install third-party software outside the repo per
  local-tool-safety), and (b) synthetic input injection into Qalculate! Qt's
  GUI on this workstation (forbidden by AGENTS.md Safety: injected input steals
  the real mouse pointer even on a private desktop).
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


def _stop_process_tree(proc):
    if proc.stdin is not None and not proc.stdin.closed:
        proc.stdin.close()
    if proc.poll() is None:
        if os.name == "nt":
            proc.kill()
        else:
            os.killpg(proc.pid, signal.SIGKILL)
        proc.wait()
    if proc.stdout is not None and not proc.stdout.closed:
        proc.stdout.close()


def run_calculator():
    build = ROOT / os.environ.get("IMPOSSIBLE_BUILD", "build/linux") / "standard-tests.exe"
    if not build.exists():
        raise SystemExit(f"missing {build}; build first with ../SDK/tools/app_build.py")
    if os.name == "nt":
        cmd = [str(build), "--controls"]
        proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=180)
        out = proc.stdout or ""
        rc = proc.returncode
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
                rc = proc.returncode
            finally:
                _stop_process_tree(proc)
    if rc != 0:
        raise SystemExit(f"standard-tests.exe --controls exited {rc}:\n{out}")
    m_ui = re.search(r"sci preview corpus \(10 exprs\): median_ms=(\d+) max_ms=(\d+)", out)
    if not m_ui:
        raise SystemExit(f"UI benchmark line not found in standard-tests output:\n{out}")
    m_eng = re.search(r"sci preview engine \(10 exprs\): median_us=(\d+) max_us=(\d+)", out)
    if not m_eng:
        raise SystemExit(f"engine benchmark line not found in standard-tests output:\n{out}")
    return int(m_ui.group(1)), int(m_ui.group(2)), int(m_eng.group(1)), int(m_eng.group(2))


def _read_answer(proc, expr):
    while True:
        line = proc.stdout.readline()
        if line == "":
            raise RuntimeError(f"qalc exited unexpectedly while evaluating {expr!r}")
        stripped = line.strip()
        if stripped:
            return stripped


def run_qalculate(qalc_bin):
    proc = subprocess.Popen(
        [qalc_bin, "-t"],
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        bufsize=1,
        start_new_session=(os.name != "nt"),
    )
    dts = []
    try:
        proc.stdin.write("set angle deg\n")
        proc.stdin.write("1+1\n")
        proc.stdin.flush()
        _read_answer(proc, "warmup 1+1")
        for expr in CORPUS:
            t0 = time.monotonic()
            proc.stdin.write(expr + "\n")
            proc.stdin.flush()
            _read_answer(proc, expr)
            dts.append((time.monotonic() - t0) * 1000.0)
    finally:
        _stop_process_tree(proc)
    return statistics.median(dts), max(dts)


def main():
    ui_med, ui_max, eng_med, eng_max = run_calculator()
    print(f"Calculator (10 exprs, event-to-painted): median_ms={ui_med} max_ms={ui_max} (budget <100ms)")
    print(f"Calculator (10 exprs, running-process engine): median_us={eng_med} max_us={eng_max}")
    if ui_max >= 100:
        raise SystemExit(f"FAIL: Calculator worst-case {ui_max} ms >= 100 ms budget")
    qalc_bin = shutil.which("qalc")
    if qalc_bin:
        q_med, q_max = run_qalculate(qalc_bin)
        print(
            f"Qalculate! ({qalc_bin}, 10 exprs, persistent interactive qalc -t): "
            f"median_ms={q_med:.3f} max_ms={q_max:.3f} "
            f"(median_us={q_med * 1000.0:.0f} max_us={q_max * 1000.0:.0f})"
        )
    else:
        print("Qalculate! (qalc): unavailable on this host (not installed); comparative speed not claimed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
