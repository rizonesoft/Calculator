"""Unit tests for the persistent interactive Qalculate! benchmark harness."""
import contextlib
import io
import math
import os
import stat
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import bench_sci_preview as bench


FAKE_QALC = """#!{python}
import os
import sys

log_path = os.environ["FAKE_QALC_LOG"]
pid_path = os.environ["FAKE_QALC_PID"]
with open(pid_path, "a", encoding="utf-8") as f:
    f.write(f"{{os.getpid()}}\\n")

for raw in sys.stdin:
    line = raw.strip()
    with open(log_path, "a", encoding="utf-8") as f:
        f.write(f"{{line}}\\n")
    if line.startswith("set "):
        continue
    sys.stdout.write(f"ok:{{line}}\\n")
    sys.stdout.flush()
"""


class BenchSciPreviewTests(unittest.TestCase):
    def test_persistent_qalc_session_runs_once_with_angle_and_warmup(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            fake_bin = tmp_path / "qalc"
            log_path = tmp_path / "queries.log"
            pid_path = tmp_path / "pids.log"
            fake_bin.write_text(FAKE_QALC.format(python=sys.executable), encoding="utf-8")
            fake_bin.chmod(fake_bin.stat().st_mode | stat.S_IXUSR)
            with mock.patch.dict(os.environ, {"FAKE_QALC_LOG": str(log_path), "FAKE_QALC_PID": str(pid_path)}):
                med_ms, max_ms = bench.run_qalculate(str(fake_bin))
            pids = pid_path.read_text(encoding="utf-8").splitlines()
            queries = log_path.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(pids), 1, f"expected single persistent qalc process, got {pids}")
            self.assertEqual(queries[:2], ["set angle deg", "1+1"])
            self.assertEqual(queries[2:], bench.CORPUS)
            self.assertTrue(math.isfinite(med_ms) and med_ms >= 0.0)
            self.assertTrue(math.isfinite(max_ms) and max_ms >= med_ms)

    def test_main_reports_unavailable_qalc_honestly(self):
        buf = io.StringIO()
        with (
            mock.patch.object(bench, "run_calculator", return_value=(9, 11, 250, 400)),
            mock.patch.object(bench.shutil, "which", return_value=None),
            contextlib.redirect_stdout(buf),
        ):
            rc = bench.main()
        out = buf.getvalue()
        self.assertEqual(rc, 0)
        self.assertIn("median_ms=9 max_ms=11", out)
        self.assertIn("median_us=250 max_us=400", out)
        self.assertIn("unavailable on this host", out)
        self.assertIn("comparative speed not claimed", out)


if __name__ == "__main__":
    unittest.main()
