"""Unit and live-pipe tests for the symmetric persistent-pipe Scientific preview benchmark."""
import contextlib
import io
import math
import os
import shutil
import sys
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bench_sci_preview as bench


FAKE_QALC = """import os
import sys

ANSWERS = {
    "1+1": "2",
    "2+3": "5",
    "10*20+5": "205",
    "sin(30)+cos(60)": "1",
    "sqrt(144)+2^8": "268",
    "50%+1.5": "2",
    "6!/120": "6",
    "log(1000)+ln(1)": "3",
    "3.14159*2": "6.28318",
    "(12+8)*(9-4)": "100",
    "1000/8": "125",
}

log_path = os.environ["FAKE_QALC_LOG"]
pid_path = os.environ["FAKE_QALC_PID"]
with open(pid_path, "a", encoding="utf-8") as f:
    f.write(f"{os.getpid()}\\n")

for raw in sys.stdin:
    line = raw.strip()
    with open(log_path, "a", encoding="utf-8") as f:
        f.write(f"{line}\\n")
    if line.startswith("set "):
        continue
    sys.stdout.write(f"{ANSWERS[line]}\\n")
    sys.stdout.flush()
"""

ERR_CORPUS_QALC = """import sys
for raw in sys.stdin:
    line = raw.strip()
    if line.startswith("set "):
        continue
    sys.stdout.write("2\\n" if line == "1+1" else "ERR\\n")
    sys.stdout.flush()
"""

ERR_WARMUP_QALC = """import sys
for raw in sys.stdin:
    line = raw.strip()
    if line.startswith("set "):
        continue
    sys.stdout.write("ERR\\n")
    sys.stdout.flush()
"""

WRONG_ANSWER_QALC = """import sys
for raw in sys.stdin:
    line = raw.strip()
    if line.startswith("set "):
        continue
    sys.stdout.write("2\\n" if line == "1+1" else "999\\n")
    sys.stdout.flush()
"""

STALL_WARMUP_QALC = """import os
import sys
import time

with open(os.environ["FAKE_QALC_PID"], "w", encoding="utf-8") as f:
    f.write(f"{os.getpid()}\\n")
time.sleep(30)
"""

STALL_MID_CORPUS_QALC = """import os
import sys
import time

with open(os.environ["FAKE_QALC_PID"], "w", encoding="utf-8") as f:
    f.write(f"{os.getpid()}\\n")

for raw in sys.stdin:
    line = raw.strip()
    if line.startswith("set "):
        continue
    if line == "1+1":
        sys.stdout.write("2\\n")
        sys.stdout.flush()
        continue
    time.sleep(30)
"""


def _write_script(path, body):
    path.write_text(body, encoding="utf-8")


def _assert_pid_gone(testcase, pid):
    if os.name == "nt":
        return
    deadline = time.monotonic() + 2.0
    while time.monotonic() < deadline:
        try:
            os.kill(pid, 0)
        except ProcessLookupError:
            return
        time.sleep(0.02)
    testcase.fail(f"stalled child PID {pid} was still alive after timeout cleanup")


class BenchSciPreviewTests(unittest.TestCase):
    def test_persistent_pipe_runs_single_process_with_angle_and_warmup(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            fake_py = tmp_path / "fake_qalc.py"
            log_path = tmp_path / "queries.log"
            pid_path = tmp_path / "pids.log"
            _write_script(fake_py, FAKE_QALC)
            with mock.patch.dict(os.environ, {"FAKE_QALC_LOG": str(log_path), "FAKE_QALC_PID": str(pid_path)}):
                med_ms, max_ms, answers = bench._run_persistent_pipe([sys.executable, str(fake_py)])
            pids = pid_path.read_text(encoding="utf-8").splitlines()
            queries = log_path.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(pids), 1, f"expected single persistent qalc process, got {pids}")
            self.assertEqual(queries[:2], ["set angle deg", "1+1"])
            self.assertEqual(queries[2:], bench.CORPUS)
            self.assertEqual(answers, [str(v) for v in bench.EXPECTED_ANSWERS])
            self.assertTrue(math.isfinite(med_ms) and med_ms >= 0.0)
            self.assertTrue(math.isfinite(max_ms) and max_ms >= med_ms)
        with mock.patch.object(bench, "_run_persistent_pipe", return_value=(1.0, 2.0, [])) as mock_pipe:
            self.assertEqual(bench.run_qalculate("qalc", timeout_s=2.5), (1.0, 2.0))
            mock_pipe.assert_called_once_with(["qalc", "-t"], timeout_s=2.5)

    def test_persistent_pipe_rejects_err_and_wrong_answers(self):
        cases = (
            ("corpus_err", ERR_CORPUS_QALC),
            ("warmup_err", ERR_WARMUP_QALC),
            ("wrong_numeric", WRONG_ANSWER_QALC),
        )
        for name, script in cases:
            with self.subTest(case=name):
                with tempfile.TemporaryDirectory() as tmp:
                    bad_py = Path(tmp) / "bad_qalc.py"
                    _write_script(bad_py, script)
                    with self.assertRaises(ValueError):
                        bench._run_persistent_pipe([sys.executable, str(bad_py)], timeout_s=5.0)

    def test_persistent_pipe_times_out_and_kills_stalled_process(self):
        for name, script in (("warmup", STALL_WARMUP_QALC), ("mid_corpus", STALL_MID_CORPUS_QALC)):
            with self.subTest(stall_at=name):
                with tempfile.TemporaryDirectory() as tmp:
                    tmp_path = Path(tmp)
                    stall_py = tmp_path / "stall_qalc.py"
                    pid_path = tmp_path / "pid.txt"
                    _write_script(stall_py, script)
                    t0 = time.monotonic()
                    with mock.patch.dict(os.environ, {"FAKE_QALC_PID": str(pid_path)}):
                        with self.assertRaises(TimeoutError):
                            bench._run_persistent_pipe([sys.executable, str(stall_py)], timeout_s=1.5)
                    elapsed = time.monotonic() - t0
                    self.assertLess(elapsed, 5.0, f"timeout took too long: {elapsed:.2f}s")
                    pid = int(pid_path.read_text(encoding="utf-8").strip())
                    _assert_pid_gone(self, pid)

    @unittest.skipUnless(os.name != "nt" and shutil.which(os.environ.get("CC", "cc")), "needs POSIX C compiler")
    def test_calculator_persistent_pipe_live(self):
        med_ms, max_ms, answers = bench.run_calculator_pipe(timeout_s=5.0)
        self.assertEqual(answers, ["5", "205", "1", "268", "2", "6", "3", "6.28318", "100", "125"])
        self.assertTrue(math.isfinite(med_ms) and 0.0 <= med_ms <= max_ms < 100.0)

    def test_main_reports_unavailable_qalc_honestly(self):
        buf = io.StringIO()
        with (
            mock.patch.object(bench, "run_calculator_ui", return_value=(9, 13)),
            mock.patch.object(bench, "run_calculator_pipe", return_value=(0.05, 0.2, ["5"] * 10)),
            mock.patch.object(bench.shutil, "which", side_effect=lambda name: None if name == "qalc" else "/usr/bin/cc"),
            contextlib.redirect_stdout(buf),
        ):
            rc = bench.main()
        out = buf.getvalue()
        self.assertEqual(rc, 0)
        self.assertIn("UI event-to-painted): median_ms=9 max_ms=13", out)
        self.assertIn("persistent pipe): median_ms=0.050 max_ms=0.200", out)
        self.assertIn("unavailable on this host", out)
        self.assertIn("comparative speed not claimed", out)


if __name__ == "__main__":
    unittest.main()
