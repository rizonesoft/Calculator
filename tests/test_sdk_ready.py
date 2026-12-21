import importlib.util
import json
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("sdk_ready", ROOT / "tools/sdk_ready.py")
sdk_ready = importlib.util.module_from_spec(spec)
spec.loader.exec_module(sdk_ready)
NEED = {"sections": ["D05 T01 §2"]}


class SdkReady(unittest.TestCase):
    def test_only_the_stamped_section_meets_the_need(self):
        for plan, held in (("| [x]    | D05 T01 §2  | Scroll view | none | 14 |", 0), ("| [ ]    | D05 T01 §2  | Scroll view | none | 14 |", 1),
                           ("| [x]    | D05 T01 §27 | Title bar | none | 13 |", 1), ("", 1)):
            with self.subTest(plan):
                self.assertEqual(len(sdk_ready.missing(NEED, lambda path: plan)), held)

    def test_a_failed_fetch_is_tried_again(self):
        with tempfile.TemporaryDirectory() as folder:
            mark = Path(folder) / "build/sdk-fetched"
            for answer, marked in ((None, False), ("", True)):
                with mock.patch.object(sdk_ready, "MARK", mark), mock.patch.object(sdk_ready, "git", return_value=answer):
                    sdk_ready.newest()
                self.assertEqual(mark.is_file(), marked)

    def test_restore_needs_every_landed_commit(self):
        commits = ['a' * 40, 'b' * 40]
        receipt = dict(landed=commits, state='done', taker='impossible/apps')
        with mock.patch.object(sdk_ready, 'git', side_effect=['', None]) as git:
            self.assertFalse(sdk_ready.request_ready(receipt, 'c' * 40))
            self.assertEqual(git.call_count, 2)
        with mock.patch.object(sdk_ready, 'git', return_value=''):
            self.assertTrue(sdk_ready.request_ready(receipt, 'c' * 40))
            for bad in ([], ['--help'], [commits[0], 'bad']):
                self.assertFalse(sdk_ready.request_ready(dict(receipt, landed=bad), 'c' * 40))

    def test_clipboard_waits_for_both_deliveries(self):
        done = json.dumps(dict(state='done', taker='impossible/apps', landed=['a' * 40]))
        with mock.patch.object(sdk_ready.subprocess, 'check_output', side_effect=[done, '{"state":"open"}']):
            self.assertFalse(sdk_ready.delivered('clipboard', True))
        with mock.patch.object(sdk_ready.subprocess, 'check_output', side_effect=[done, done]), \
                mock.patch.object(sdk_ready, 'git', side_effect=['', '', '| [x] | D05 T01 §12 | Menus |']):
            self.assertTrue(sdk_ready.delivered('clipboard', True))

    def test_every_need_has_its_probe(self):
        plan = json.loads((ROOT / "todo/plan.json").read_text(encoding="utf-8"))
        for name in json.loads((ROOT / "tools/sdk_needs.json").read_text(encoding="utf-8")):
            self.assertIn(name, plan["needs"])
            self.assertEqual(plan["probes"][name], ["python3", "tools/sdk_ready.py", name])


if __name__ == "__main__":
    unittest.main()
