"""The comparison itself, without a browser: tests/ has to run where Playwright is not installed."""
import copy
import importlib.util
import json
import unittest
from pathlib import Path

try:
    import numpy as np
except ImportError:
    np = None

ROOT = Path(__file__).resolve().parents[1]


def module():
    spec = importlib.util.spec_from_file_location("check_design", ROOT / "design/check_design.py")
    made = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(made)
    return made


@unittest.skipUnless(np is not None and importlib.util.find_spec("PIL"), "needs NumPy and Pillow")
class Compare(unittest.TestCase):
    def setUp(self):
        self.check = module()
        self.layouts = json.loads(self.check.LAYOUT.read_text(encoding="utf-8"))

    def test_every_state_has_both_frames(self):
        self.assertEqual({p.stem for p in self.check.FRAMES.glob("*.png")}, {f"{s}-{t}" for s in self.layouts for t in ("dark", "light")})

    def test_planted_faults_are_refused(self):
        state = next(iter(self.layouts))
        frames = {f"{state}-{t}": np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-{t}.png").convert("RGB")) for t in ("dark", "light")}
        self.assertEqual(list(self.check.controls(frames, {state: self.layouts[state]})), [])
        for frame in frames.values():
            self.assertIsNone(self.check.compare_frame(frame, frame, self.layouts[state]))
            self.assertIn("is ", self.check.compare_frame(frame, frame[:, :-1], self.layouts[state]))

    def test_every_property_of_an_element_counts(self):
        want = next(iter(self.layouts.values()))
        self.assertIsNone(self.check.compare_layout(want, copy.deepcopy(want)))
        at = next(i for i, item in enumerate(want["items"]) if item.get("text"))
        for what, value in (("box", [0, 0, 1, 1]), ("type", [99, 400]), ("radius", 99), ("ink", ["red", "red"]), ("fill", ["red", "red"]), ("text", "planted")):
            with self.subTest(what):
                got = copy.deepcopy(want)
                got["items"][at][what] = value
                self.assertIsNotNone(self.check.compare_layout(want, got))
        extra = copy.deepcopy(want)
        extra["items"].append({"name": "planted", "box": [0, 0, 1, 1]})
        self.assertIn("not in the design", self.check.compare_layout(want, extra))

    def test_scientific_preview_negative_mutations(self):
        state = "scientific-preview"
        layout = self.layouts[state]
        frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-dark.png").convert("RGB"))
        self.assertIsNone(self.check.compare_frame(frame, frame, layout))
        preview_item = next(i for i in layout["items"] if i.get("text") == "= 32.5")
        px, py, pw, ph = (int(round(v)) for v in preview_item["box"])
        # 1. Erased "= 32.5" preview text must be rejected.
        erased = frame.copy()
        bg = tuple(int(c) for c in np.median(erased[py:py + ph, px:px + 40].reshape(-1, 3), axis=0))
        erased[py:py + ph, px:px + pw] = bg
        self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
        # 2. Displaced "= 32.5" preview text must be rejected.
        displaced = frame.copy()
        band = frame[py:py + ph, px:px + pw].copy()
        displaced[py:py + ph, px:px + pw] = bg
        shift = 24
        displaced[py:py + ph, px:px + pw - shift] = band[:, shift:]
        self.assertIsNotNone(self.check.compare_frame(frame, displaced, layout))
        # 3. Erased caret must be rejected.
        res_item = next(i for i in layout["items"] if i.get("text") == "sin(30)+√(16)×2^3")
        rx, ry, rw, rh = (int(round(v)) for v in res_item["box"])
        caret_bg = np.median(frame[ry:ry + rh, rx:rx + 8].reshape(-1, 3), axis=0)
        erased_caret = frame.copy()
        erased_caret[ry + 8:ry + rh - 4, rx + rw - 9:rx + rw - 2] = caret_bg
        self.assertIsNotNone(self.check.compare_frame(frame, erased_caret, layout))
        # 4. Displaced caret must be rejected.
        moved_caret = erased_caret.copy()
        strip = frame[ry + 8:ry + rh - 4, rx + rw - 7:rx + rw - 5].copy()
        moved_caret[ry + 8:ry + rh - 4, rx + rw - 16:rx + rw - 14] = strip
        self.assertIsNotNone(self.check.compare_frame(frame, moved_caret, layout))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_scientific_preview_html_interactive(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            # Navigate to Scientific and drive real editing/suppression/angle/Settings transitions.
            page.evaluate("go('Scientific'); S.sci=''; S.done=false; S.deg=true; S.preview=true; render()")
            for label in ("4", "2"):
                page.get_by_role("button", name=label, exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "")
            for label in ("+", "3"):
                page.get_by_role("button", name=label, exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= 45")
            page.get_by_role("button", name="Backspace").click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "")
            page.get_by_role("button", name="5", exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= 47")
            page.get_by_role("button", name="Clear").click()
            for label in ("sin", "3", "0", ")"):
                page.get_by_role("button", name=label, exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= 0.5")
            page.get_by_role("button", name="Switch degrees and radians").click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= \u22120.98803162409286")
            page.get_by_role("button", name="Switch degrees and radians").click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= 0.5")
            # Navigate to Settings, verify Live preview switch reachable at 360 px width, toggle off.
            page.evaluate("go('Settings')")
            sw = page.get_by_role("switch", name="Live preview")
            self.assertTrue(sw.is_visible())
            box = sw.bounding_box()
            self.assertIsNotNone(box)
            sw.click()
            self.assertEqual(sw.get_attribute("aria-checked"), "false")
            # Return to Scientific: expression and editing caret preserved, preview hidden.
            page.evaluate("go('Scientific')")
            self.assertEqual(page.locator(".res").inner_text().strip(), "sin(30)")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "")
            caret_off = page.evaluate("""() => {
                const r = document.querySelector('.res');
                const s = getComputedStyle(r, '::after');
                return {editing: r.classList.contains('editing'), w: s.width, bg: s.backgroundColor};
            }""")
            self.assertTrue(caret_off["editing"])
            self.assertEqual(caret_off["w"], "2px")
            self.assertNotIn(caret_off["bg"], ("", "transparent", "rgba(0, 0, 0, 0)"))
            # Toggle back on: expression and editing caret preserved, preview restored.
            page.evaluate("go('Settings')")
            page.get_by_role("switch", name="Live preview").click()
            page.evaluate("go('Scientific')")
            self.assertEqual(page.locator(".res").inner_text().strip(), "sin(30)")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "= 0.5")
            caret_on = page.evaluate("""() => {
                const r = document.querySelector('.res');
                const s = getComputedStyle(r, '::after');
                return {editing: r.classList.contains('editing'), w: s.width, bg: s.backgroundColor};
            }""")
            self.assertTrue(caret_on["editing"])
            self.assertEqual(caret_on["w"], "2px")
            self.assertNotIn(caret_on["bg"], ("", "transparent", "rgba(0, 0, 0, 0)"))
            browser.close()

    def test_scientific_error_negative_mutations(self):
        state = "scientific-error"
        layout = self.layouts[state]
        frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-dark.png").convert("RGB"))
        self.assertIsNone(self.check.compare_frame(frame, frame, layout))
        hint_item = next(i for i in layout["items"] if i.get("text") == "Enter a number after +")
        hx, hy, hw, hh = (int(round(v)) for v in hint_item["box"])
        bg = tuple(int(c) for c in np.median(frame[hy:hy + hh, hx:hx + 40].reshape(-1, 3), axis=0))
        erased = frame.copy()
        erased[hy:hy + hh, hx:hx + hw] = bg
        self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
        displaced = frame.copy()
        band = frame[hy:hy + hh, hx:hx + hw].copy()
        displaced[hy:hy + hh, hx:hx + hw] = bg
        displaced[hy:hy + hh, hx:hx + hw - 120] = band[:, 120:]
        self.assertIsNotNone(self.check.compare_frame(frame, displaced, layout))
        expr_item = next(i for i in layout["items"] if i.get("text") == "sin(30+)+2^3")
        ex, ey, ew, eh = (int(round(v)) for v in expr_item["box"])
        ebg = np.median(frame[ey:ey + eh, ex:ex + 16].reshape(-1, 3), axis=0)
        erased_marker = frame.copy()
        erased_marker[ey:ey + eh, ex + ew - 150:ex + ew - 40] = ebg
        self.assertIsNotNone(self.check.compare_frame(frame, erased_marker, layout))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_scientific_error_html_interactive(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            page.evaluate("setState('Scientific error')")
            self.assertEqual(page.locator(".res.sci-err").inner_text().strip(), "Enter a number after +")
            self.assertEqual(page.locator(".expr.sci-err").get_attribute("data-expr"), "sin(30+)+2^3")
            for label in ("M+", "M\u2212", "MS"):
                self.assertTrue(page.locator(".mem button", has_text=label).is_disabled())
            # Typing at the displayed correction caret fixes sin(30+)+2^3 in place.
            page.get_by_role("button", name="0", exact=True).click()
            self.assertEqual(page.locator(".res").inner_text().strip(), "sin(30+0)+2^3")
            page.get_by_role("button", name="=", exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "sin(30+0)+2^3 =")
            self.assertEqual(page.locator(".res").inner_text().strip(), "8.5")
            # Evaluator diagnostics match native contract for root comma, fractional degree, and unary arg span.
            def eval_err(expr, orig_len):
                return page.evaluate(
                    "([e, n]) => { try { evaluate(e, n); return null; }"
                    " catch (err) { return {msg: err.message, start: err.start, end: err.end, caret: err.caret}; } }",
                    [expr, orig_len],
                )
            self.assertEqual(eval_err("root(8,)", 7), {"msg": "Enter a number after ,", "start": 6, "end": 7, "caret": 7})
            self.assertEqual(eval_err("root(-8,2.5)", 12), {"msg": "Invalid input", "start": 8, "end": 11, "caret": 11})
            self.assertEqual(eval_err("sqrt(-1)", 8), {"msg": "sqrt requires value \u2265 0", "start": 5, "end": 7, "caret": 7})
            # Multi-keystroke correction keeps the correction caret across inserts and backspaces.
            page.get_by_role("button", name="Clear").click()
            for label in ("sin", ")", "="):
                page.get_by_role("button", name=label, exact=True).click()
            self.assertEqual(page.locator(".res.sci-err").inner_text().strip(), "sin expects 1 argument")
            for label in ("3", "0", "="):
                page.get_by_role("button", name=label, exact=True).click()
            self.assertEqual(page.locator(".expr").inner_text().strip(), "sin(30) =")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0.5")
            page.evaluate("S.sci='foo(1)+2^3';S.done=false;S.err='';S.sciCaret=null;run('=');")
            self.assertEqual(page.locator(".res.sci-err").inner_text().strip(), "Unknown function: foo")
            page.evaluate("for (const k of ['\u232b','\u232b','\u232b','a','b','s','=']) run(k);")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "abs(1)+2^3 =")
            self.assertEqual(page.locator(".res").inner_text().strip(), "9")
            # ASCII * and / tokenize and diagnose consistently with native engine.
            self.assertEqual(eval_err("2*", 2), {"msg": "Enter a number after \u00d7", "start": 1, "end": 2, "caret": 2})
            self.assertEqual(eval_err("2/", 2), {"msg": "Enter a number after \u00f7", "start": 1, "end": 2, "caret": 2})
            self.assertEqual(page.evaluate("evaluate('6*7', 3)"), "42")
            self.assertEqual(page.evaluate("evaluate('8/2', 3)"), "4")
            self.assertEqual(eval_err("8/0", 3), {"msg": "Cannot divide by zero", "start": 1, "end": 2, "caret": 2})
            page.evaluate("setState('Scientific error')")
            page.get_by_role("button", name="Switch degrees and radians").click()
            self.assertEqual(page.locator(".res.sci-err").count(), 0)
            browser.close()


if __name__ == "__main__":
    unittest.main()
