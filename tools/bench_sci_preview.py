"""Repeatable 10-expression Scientific live-preview latency benchmark.

Symmetric persistent-pipe design:
- Both Calculator (`tools/sci_preview_bench.c` compiled against `engine/*.c`)
  and Qalculate! (`qalc -t`) run through the identical `_run_persistent_pipe`
  harness: one persistent process, `set angle deg`, warmup `"1+1"`, then one
  line-delimited stdin/stdout round trip per expression with deadline-bounded
  reads via a daemon reader thread and queue (so a stalled child raises
  `TimeoutError` and is terminated cleanly instead of hanging forever).
- Separately, `run_calculator_ui()` runs `standard-tests.exe --controls` on the
  same 10-expression corpus to enforce Calculator's mandatory UI
  event-to-painted `<100 ms` budget.

Scope and host limits:
- Inside scope on this host: Calculator UI event-to-painted latency
  (`median_ms`/`max_ms`, `<100 ms` budget), Calculator persistent-pipe latency
  (`median_ms`/`max_ms` and `median_us`/`max_us`), and the shared persistent
  `qalc -t` harness including stall timeout and process-tree cleanup verified
  by `tests/test_bench_sci_preview.py`.
- Outside this unattended host's scope: (a) live `qalc` execution when `qalc`
  is not installed (`apt-cache policy qalc` reports `Installed: (none)`;
  unattended runs cannot invoke `sudo` or install third-party software outside
  the repo per `local-tool-safety`), and (b) synthetic input injection into
  Qalculate! Qt's GUI on this workstation (forbidden by `AGENTS.md` Safety:
  injected input steals the real mouse pointer even on a private desktop).
"""
import os
import queue
import re
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import threading
import time
from decimal import Decimal, InvalidOperation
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

WARMUP = ("1+1", Decimal("2"))
EXPECTED_ANSWERS = [
    Decimal("5"),
    Decimal("205"),
    Decimal("1"),
    Decimal("268"),
    Decimal("2"),
    Decimal("6"),
    Decimal("3"),
    Decimal("6.28318"),
    Decimal("100"),
    Decimal("125"),
]
ANSWER_TOL = Decimal("1e-6")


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


def _parse_engine_sources():
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    m = re.search(r"^set\(ENGINE\s+([^)]*)\)", cmake, flags=re.MULTILINE | re.DOTALL)
    if not m:
        raise RuntimeError("CMakeLists.txt has no set(ENGINE ...)")
    return m.group(1).split()


def build_calculator_cli(out_dir):
    cc = os.environ.get("CC", "cc")
    sdk_inc = sdk_tools().parent / "include"
    cli = Path(out_dir) / ("sci-preview-bench.exe" if os.name == "nt" else "sci-preview-bench")
    engine_sources = [str(ROOT / rel) for rel in _parse_engine_sources()]
    cmd = [
        cc, "-std=gnu23", "-O2",
        f"-I{ROOT / 'engine'}",
        f"-I{sdk_inc}",
        "-o", str(cli),
        str(ROOT / "tools/sci_preview_bench.c"),
        str(ROOT / "tests/linux_host.c"),
        *engine_sources,
        "-lpthread",
    ]
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=120)
    if proc.returncode != 0:
        raise RuntimeError(f"failed to build sci-preview-bench (exit {proc.returncode}):\n{proc.stdout}")
    return cli


def _start_line_reader(stream):
    lines = queue.Queue()

    def _pump():
        while True:
            line = stream.readline()
            if line == "":
                lines.put(None)
                return
            lines.put(line)

    thread = threading.Thread(target=_pump, daemon=True)
    thread.start()
    return lines


def _read_answer(lines, expr, timeout_s):
    deadline = time.monotonic() + timeout_s
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError(f"timed out after {timeout_s:.2f}s waiting for answer to {expr!r}")
        try:
            line = lines.get(timeout=remaining)
        except queue.Empty as exc:
            raise TimeoutError(f"timed out after {timeout_s:.2f}s waiting for answer to {expr!r}") from exc
        if line is None:
            raise RuntimeError(f"process exited unexpectedly while evaluating {expr!r}")
        stripped = line.strip()
        if stripped:
            return stripped


def _parse_numeric(text):
    token = text.strip()
    for prefix in ("approx.", "≈", "="):
        if token.startswith(prefix):
            token = token[len(prefix):].strip()
    token = token.replace("\u2212", "-")
    if not token or token.upper() == "ERR":
        return None
    if "/" in token:
        parts = token.split("/")
        if len(parts) != 2:
            return None
        try:
            num = Decimal(parts[0].strip())
            den = Decimal(parts[1].strip())
        except InvalidOperation:
            return None
        if den == 0:
            return None
        return num / den
    try:
        return Decimal(token)
    except InvalidOperation:
        return None


def _validate_answer(expr, got, expected):
    val = _parse_numeric(got)
    if val is None or abs(val - expected) > ANSWER_TOL:
        raise ValueError(f"invalid benchmark answer for {expr!r}: got {got!r}, expected {expected}")


def _run_persistent_pipe(cmd, corpus=CORPUS, expected=EXPECTED_ANSWERS, timeout_s=5.0):
    if len(corpus) != len(expected):
        raise ValueError(f"corpus length ({len(corpus)}) != expected length ({len(expected)})")
    proc = subprocess.Popen(
        cmd,
        stdin=subprocess.PIPE,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
        text=True,
        bufsize=1,
        start_new_session=(os.name != "nt"),
    )
    lines = _start_line_reader(proc.stdout)
    dts = []
    answers = []
    try:
        proc.stdin.write("set angle deg\n")
        proc.stdin.write(WARMUP[0] + "\n")
        proc.stdin.flush()
        warmup_ans = _read_answer(lines, f"warmup {WARMUP[0]}", timeout_s)
        _validate_answer(WARMUP[0], warmup_ans, WARMUP[1])
        for expr, exp in zip(corpus, expected):
            t0 = time.monotonic()
            proc.stdin.write(expr + "\n")
            proc.stdin.flush()
            ans = _read_answer(lines, expr, timeout_s)
            dt_ms = (time.monotonic() - t0) * 1000.0
            _validate_answer(expr, ans, exp)
            answers.append(ans)
            dts.append(dt_ms)
    finally:
        _stop_process_tree(proc)
    return statistics.median(dts), max(dts), answers


def run_calculator_pipe(timeout_s=5.0):
    with tempfile.TemporaryDirectory() as temp:
        cli = build_calculator_cli(temp)
        return _run_persistent_pipe([str(cli)], timeout_s=timeout_s)


def run_qalculate(qalc_bin, timeout_s=5.0):
    med_ms, max_ms, _answers = _run_persistent_pipe([qalc_bin, "-t"], timeout_s=timeout_s)
    return med_ms, max_ms


def run_calculator_ui():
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
    return int(m_ui.group(1)), int(m_ui.group(2))


def main():
    ui_med, ui_max = run_calculator_ui()
    print(f"Calculator (10 exprs, UI event-to-painted): median_ms={ui_med} max_ms={ui_max} (budget <100ms)")
    if ui_max >= 100:
        raise SystemExit(f"FAIL: Calculator worst-case {ui_max} ms >= 100 ms budget")
    if shutil.which(os.environ.get("CC", "cc")):
        cp_med, cp_max, _answers = run_calculator_pipe()
        print(
            f"Calculator (10 exprs, persistent pipe): median_ms={cp_med:.3f} max_ms={cp_max:.3f} "
            f"(median_us={cp_med * 1000.0:.0f} max_us={cp_max * 1000.0:.0f})"
        )
    qalc_bin = shutil.which("qalc")
    if qalc_bin:
        q_med, q_max = run_qalculate(qalc_bin)
        print(
            f"Qalculate! ({qalc_bin}, 10 exprs, persistent pipe): "
            f"median_ms={q_med:.3f} max_ms={q_max:.3f} "
            f"(median_us={q_med * 1000.0:.0f} max_us={q_max * 1000.0:.0f})"
        )
    else:
        print("Qalculate! (qalc): unavailable on this host (not installed); comparative speed not claimed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
