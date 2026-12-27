"""The comparison itself, without a browser: tests/ has to run where Playwright is not installed."""
import copy
import importlib.util
import json
import re
import subprocess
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

    def test_programmer_carry_negative_mutations(self):
        state = "programmer-carry"
        layout = self.layouts[state]
        frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-dark.png").convert("RGB"))
        self.assertIsNone(self.check.compare_frame(frame, frame, layout))
        carry_item = next(i for i in layout["items"] if i.get("text") == "Carry 1")
        cx, cy, cw, ch = (int(round(v)) for v in carry_item["box"])
        bg = tuple(int(c) for c in np.median(frame[cy:cy + ch, cx:cx + 8].reshape(-1, 3), axis=0))
        erased = frame.copy()
        erased[cy:cy + ch, cx:cx + cw] = bg
        self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
        shifted = frame.copy()
        band = frame[cy:cy + ch, cx:cx + cw].copy()
        shifted[cy:cy + ch, cx:cx + cw] = bg
        if cx >= 12:
            shifted[cy:cy + ch, cx - 12:cx + cw - 12] = band
        self.assertIsNotNone(self.check.compare_frame(frame, shifted, layout))

    def test_programmer_carry_html_interactive(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            page.evaluate("go('Programmer'); S.hist=[]; S.mem=[]; Object.assign(S.p,{v:0n,a:null,op:'',lastOp:'',lastB:0n,base:16,bits:8,signed:false,view:'keys',fresh:true,carry:false}); render();")
            carry = page.locator(".prow .carry")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            self.assertEqual(carry.get_attribute("role"), "status")
            signed_before = page.get_by_role("button", name="Signed or unsigned").bounding_box()
            word_before = page.get_by_role("button", name="Word size").bounding_box()
            # Independent interactive FF + 1 = in unsigned BYTE HEX -> 0, Carry 1.
            page.evaluate("for (const k of ['F','F','+','1','=']) run(k);")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            # Neighbouring strip controls do not shift across Carry 0 -> Carry 1 (Regular 400 -> Semibold 600).
            self.assertEqual(page.get_by_role("button", name="Signed or unsigned").bounding_box(), signed_before)
            self.assertEqual(page.get_by_role("button", name="Word size").bounding_box(), word_before)
            # Check Bits view stationary layout too.
            page.get_by_role("button", name="Bits", exact=True).click()
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            self.assertEqual(page.get_by_role("button", name="Signed or unsigned").bounding_box(), signed_before)
            self.assertEqual(page.get_by_role("button", name="Word size").bounding_box(), word_before)
            page.get_by_role("button", name="Keypad", exact=True).click()
            # Context menu RCL 1 = -> 1, Carry 0; RCR 1 = -> 80, Carry 1 (wait: 0x01 RCR 1 with C=0 -> 0x00, C=1).
            page.locator("button[data-k='ROL']").click(button="right")
            page.get_by_role("menuitemradio", name="Rotate left through carry").click()
            self.assertTrue(page.locator("button[data-k='ROL']").evaluate("el => el.classList.contains('pend')"))
            self.assertEqual(page.get_by_role("button", name="Signed or unsigned").bounding_box(), signed_before)
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "1")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            page.locator("button[data-k='ROR']").click(button="right")
            page.get_by_role("menuitemradio", name="Rotate right through carry").click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            # Zero-count RCL 0 preserves value and carry.
            page.evaluate("run('RCL'); run('0'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            # Asr on 0x80 signed BYTE: 0x80 Asr 1 -> 0xC0, Carry 0; repeated = -> 0xE0, Carry 0.
            page.evaluate("run('C'); S.p.signed=true; S.p.bits=8; S.p.base=16; for (const k of ['8','0']) run(k);")
            page.locator("button[data-k='\u00bb']").click(button="right")
            page.get_by_role("menuitemradio", name="Arithmetic shift right").click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "C0")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            page.evaluate("run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "E0")
            # Ordinary CE preserves Carry 1; error recovery clears Carry 0 and disables menu items.
            page.evaluate("run('C'); S.p.signed=false; S.p.bits=8; S.p.base=16; for (const k of ['F','F','+','1','=']) run(k);")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            page.evaluate("run('CE');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            page.evaluate("run('\u00f7'); run('0'); run('=');")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            page.locator("button[data-k='ROL']").click(button="right")
            self.assertTrue(page.get_by_role("menuitemradio", name="Rotate left through carry").is_disabled())
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".fly").count(), 0)
            # Word-size narrowing resizes accumulator and previous operand too (Finding 2).
            page.evaluate("run('C'); progResize(16); S.p.signed=false; S.p.base=16; for (const k of ['1','0','0']) run(k); run('RCL'); progResize(8); run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            # Touch long-press on ROL opens menu and release does not execute ROL (Finding 1).
            page.evaluate("run('C'); progResize(8); S.p.signed=false; S.p.base=16; run('1');")
            page.evaluate("""() => {
                const b = document.querySelector("button[data-k='ROL']");
                b.dispatchEvent(new PointerEvent('pointerdown', {pointerType:'touch', bubbles:true}));
            }""")
            page.wait_for_timeout(520)
            self.assertEqual(page.locator(".fly").count(), 1)
            page.evaluate("""() => {
                const b = document.querySelector("button[data-k='ROL']");
                b.dispatchEvent(new PointerEvent('pointerup', {pointerType:'touch', bubbles:true}));
                b.click();
            }""")
            self.assertEqual(page.evaluate("S.p.op"), "")
            page.keyboard.press("Escape")
            # History recall of Programmer entry resets Carry 0; Memory recall preserves Carry 1; out-of-range refused (Finding 3).
            page.evaluate("S.hist=[]; S.mem=['42', '999']; run('C'); S.p.bits=8; S.p.signed=false; S.p.base=16; for (const k of ['F','F','+','1','=']) run(k);")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            page.evaluate("S.pane=true; S.tab='Memory'; render();")
            page.locator(".list .ent b").nth(1).click()  # 999 out of unsigned BYTE range
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            page.locator(".list .ent b").nth(0).click()  # 42 valid -> 0x2A, Carry preserved
            self.assertEqual(page.locator(".res").inner_text().strip(), "2A")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            page.evaluate("S.tab='History'; render();")
            page.locator(".list .ent b").nth(0).click()  # Programmer history -> resets Carry 0
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            # Round 1 Finding 3: signed minimum / -1 matches engine/prog.c (returns 0x80, preserves Carry 1, no error).
            page.evaluate("S.pane=false; run('C'); Object.assign(S.p,{bits:8,signed:true,base:16}); for (const k of ['F','F','+','1','=','8','0','\u00f7','F','F','=']) run(k);")
            self.assertEqual(page.locator(".res").inner_text().strip(), "80")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            self.assertEqual(page.evaluate("S.err"), "")
            # Round 1 Finding 4: Hex C button and keyboard 'c' recover from error state like other digits.
            page.evaluate("run('1'); run('\u00f7'); run('0'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "Cannot divide by zero")
            page.locator("button[data-k='C#']").click()
            self.assertEqual(page.evaluate("S.err"), "")
            self.assertEqual(page.locator(".res").inner_text().strip(), "C")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            page.evaluate("run('1'); run('\u00f7'); run('0'); run('=');")
            page.keyboard.press("c")
            self.assertEqual(page.evaluate("S.err"), "")
            self.assertEqual(page.locator(".res").inner_text().strip(), "C")
            # Round 1 Finding 8: NOT / bit edit / recall keep pending op intact (afterOp separated from fresh).
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16}); for (const k of ['F','F','+','F','F','NOT']) run(k);")
            page.locator("button[data-k='ROL']").click(button="right")
            page.get_by_role("menuitemradio", name="Rotate left through carry").click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "FE")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            # Bit toggle after pending op preserves pending op (FF + (FF ^ 1) = FF + FE = 0x1FD -> FD, Carry 1).
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,view:'bits'}); for (const k of ['F','F','+']) run(k);")
            page.get_by_role("button", name="Bit 0", exact=True).click()
            page.evaluate("run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "FD")
            self.assertEqual(carry.inner_text().strip(), "Carry 1")
            # Round 1 Finding 9: Collision-driven .prow wrap when strip exceeds container width; zero overlap.
            page.evaluate("Object.assign(S.p,{bits:64,signed:false,view:'keys'}); render();")
            page.evaluate("() => { const w = document.querySelector('.prow'); w.style.width = '250px'; const cs = [...w.children]; fitProgStrip(w, cs[0], cs[1], cs[3], cs[4], cs[5]); }")
            self.assertTrue(page.locator(".prow").evaluate("el => el.classList.contains('wrapped')"))
            boxes = page.evaluate("""() => {
                const w = document.querySelector('.prow');
                const r = sel => { const b = w.querySelector(sel).getBoundingClientRect(); return {l:b.left,r:b.right,t:b.top,b:b.bottom}; };
                return {keys: r('[aria-label=Keypad]'), bits: r('[aria-label=Bits]'), carry: r('.carry'), sig: r('[aria-label="Signed or unsigned"]'), word: r('[aria-label="Word size"]')};
            }""")
            overlap = lambda a, b: a["l"] < b["r"] and b["l"] < a["r"] and a["t"] < b["b"] and b["t"] < a["b"]
            for k in ("keys", "bits", "sig", "word"):
                self.assertFalse(overlap(boxes["carry"], boxes[k]), f"carry overlaps {k}")
            self.assertGreaterEqual(boxes["carry"]["t"], boxes["bits"]["b"])
            page.evaluate("render();")
            # Round 1 Finding 10: Shift+F10 focuses checked menuitem, ArrowDown+Enter selects RCL, Escape restores focus.
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,shiftArith:false,rotateCarry:false}); for (const k of ['F','F','+','1','=']) run(k);")
            rol = page.locator("button[data-k='ROL']")
            rol.focus()
            page.keyboard.press("Shift+F10")
            self.assertEqual(page.evaluate("document.activeElement?.getAttribute('role')"), "menuitemradio")
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".fly").count(), 0)
            self.assertEqual(page.evaluate("document.activeElement?.dataset?.k"), "ROL")
            page.keyboard.press("Shift+F10")
            page.keyboard.press("ArrowDown")
            page.keyboard.press("Enter")
            self.assertEqual(page.evaluate("S.p.op"), "RCL")
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "1")
            self.assertEqual(carry.inner_text().strip(), "Carry 0")
            browser.close()

    def test_flyout_fast_close_does_not_leak_pointerdown(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            # Fast-closing a flyout before setTimeout(0) fires must not leak a stale pointerdown listener.
            page.evaluate("go('Programmer'); S.hist=[]; S.mem=[]; Object.assign(S.p,{v:0n,a:null,op:'',lastOp:'',lastB:0n,base:16,bits:8,signed:false,view:'keys',fresh:true,afterOp:false,carry:false}); for (const k of ['F','F','+','F','F','NOT']) run(k); render();")
            page.evaluate("""() => {
                const rol = document.querySelector("button[data-k='ROL']");
                rol.dispatchEvent(new MouseEvent('contextmenu', {bubbles:true, cancelable:true}));
                closeFly();
            }""")
            page.wait_for_timeout(30)
            page.locator("button[data-k='ROL']").click(button="right")
            page.get_by_role("menuitemradio", name="Rotate left through carry").click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.evaluate("S.p.op"), "")
            self.assertEqual(page.locator(".res").inner_text().strip(), "FE")
            self.assertEqual(page.locator(".prow .carry").inner_text().strip(), "Carry 1")
            # Same fast-close leak check for navpane().
            page.evaluate("""() => {
                navpane();
                document.querySelector(".navpane [aria-label='Close navigation']").click();
            }""")
            page.wait_for_timeout(30)
            page.evaluate("navpane();")
            page.locator(".navpane button", has_text="Scientific").click()
            self.assertEqual(page.evaluate("S.mode"), "Scientific")
            browser.close()

    def test_programmer_shift_negative_mutations(self):
        state = "programmer-shift"
        layout = self.layouts[state]
        frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-dark.png").convert("RGB"))
        self.assertIsNone(self.check.compare_frame(frame, frame, layout))
        for label in ("ASR", "RCL", "RCR"):
            with self.subTest(label=label):
                item = next(i for i in layout["items"] if i.get("text") == label)
                x, y, w, h = (int(round(v)) for v in item["box"])
                bg = np.median(frame[y + 4:y + 10, x + 4:x + w - 4].reshape(-1, 3), axis=0)
                erased = frame.copy()
                erased[y + 10:y + h - 10, x + 6:x + w - 6] = bg
                self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
                displaced = erased.copy()
                src = frame[y + 10:y + h - 10, x + 6:x + w - 20].copy()
                displaced[y + 10:y + h - 10, x + 20:x + w - 6] = src
                self.assertIsNotNone(self.check.compare_frame(frame, displaced, layout))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_programmer_shift_html_interactive(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            page.evaluate("go('Programmer'); S.hist=[]; S.mem=[]; Object.assign(S.p,{v:0n,a:null,op:'',lastOp:'',lastB:0n,base:16,bits:8,signed:false,view:'keys',fresh:true,afterOp:false,carry:false,shiftArith:false,rotateCarry:false}); render();")
            # Default labels and radio hints.
            k9 = page.locator("button[data-k='\u00bb']")
            k30 = page.locator("button[data-k='ROL']")
            k31 = page.locator("button[data-k='ROR']")
            self.assertEqual(k9.inner_text().strip(), "\u00bb")
            self.assertEqual(k30.inner_text().strip(), "ROL")
            self.assertEqual(k31.inner_text().strip(), "ROR")
            k9.click(button="right")
            lsr_radio = page.get_by_role("menuitemradio", name="Logical shift right")
            asr_radio = page.get_by_role("menuitemradio", name="Arithmetic shift right")
            self.assertEqual(lsr_radio.get_attribute("aria-checked"), "true")
            self.assertEqual(asr_radio.get_attribute("aria-checked"), "false")
            self.assertIn("LSR \u00b7 F3", lsr_radio.inner_text())
            self.assertIn("ASR \u00b7 F3", asr_radio.inner_text())
            asr_radio.click()
            self.assertTrue(page.evaluate("S.p.shiftArith"))
            self.assertEqual(k9.inner_text().strip(), "ASR")
            self.assertEqual(k9.get_attribute("aria-label"), "Arithmetic shift right")
            # One-click repeated ASR without reopening menu.
            page.evaluate("run('C'); for (const k of ['8','0']) run(k);")
            self.assertTrue(page.evaluate("S.p.shiftArith"))
            k9.click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "C0")
            # Reselecting already-checked radio item still executes.
            k9.click(button="right")
            self.assertEqual(page.get_by_role("menuitemradio", name="Arithmetic shift right").get_attribute("aria-checked"), "true")
            page.get_by_role("menuitemradio", name="Arithmetic shift right").click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "E0")
            # Coupled ROL/ROR <-> RCL/RCR mode and radio hints + 1-bit rotate menu items.
            k30.click(button="right")
            self.assertIn("ROL \u00b7 F4", page.locator(".fly [role=menuitemradio]").nth(0).inner_text())
            self.assertIn("RCL \u00b7 F4", page.locator(".fly [role=menuitemradio]").nth(1).inner_text())
            self.assertIn("Ctrl+Shift+L", page.locator(".fly [role=menuitem]").nth(0).inner_text())
            page.get_by_role("menuitemradio", name="Rotate left through carry").click()
            self.assertTrue(page.evaluate("S.p.rotateCarry"))
            self.assertEqual(k30.inner_text().strip(), "RCL")
            self.assertEqual(k31.inner_text().strip(), "RCR")
            # Escape cancels menu without changing mode.
            k31.click(button="right")
            self.assertIn("RCR \u00b7 F4", page.locator(".fly [role=menuitemradio]").nth(1).inner_text())
            self.assertIn("Ctrl+Shift+R", page.locator(".fly [role=menuitem]").nth(0).inner_text())
            page.keyboard.press("Escape")
            self.assertTrue(page.evaluate("S.p.rotateCarry"))
            # F3/F4 during pending op relabels without mutating pending op; pending ring never aliases mismatched mode.
            page.evaluate("run('C'); S.p.shiftArith=false; S.p.rotateCarry=false; for (const k of ['8','0']) run(k); render();")
            k9.click()
            self.assertTrue(k9.evaluate("el => el.classList.contains('pend')"))
            page.keyboard.press("F3")
            self.assertTrue(page.evaluate("S.p.shiftArith"))
            self.assertEqual(k9.inner_text().strip(), "ASR")
            self.assertFalse(k9.evaluate("el => el.classList.contains('pend')"))
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "40")  # logical shift preserved
            # Next click uses ASR.
            page.evaluate("run('C'); for (const k of ['8','0']) run(k);")
            k9.click()
            page.evaluate("run('1'); run('=');")
            self.assertEqual(page.locator(".res").inner_text().strip(), "C0")
            # F4 toggle non-mutating.
            page.keyboard.press("F4")
            self.assertTrue(page.evaluate("S.p.rotateCarry"))
            self.assertEqual(k30.inner_text().strip(), "RCL")
            self.assertEqual(k31.inner_text().strip(), "RCR")
            # Ctrl+Shift+L / Ctrl+Shift+R single-bit rotate through carry (idle + pending 10+2 + pending 8/0 error stop).
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,carry:false}); run('8'); run('0');")
            page.keyboard.press("Control+Shift+L")
            self.assertEqual(page.locator(".res").inner_text().strip(), "0")
            self.assertEqual(page.locator(".prow .carry").inner_text().strip(), "Carry 1")
            self.assertTrue(page.evaluate("S.p.shiftArith && S.p.rotateCarry"))
            page.keyboard.press("Control+Shift+R")
            self.assertEqual(page.locator(".res").inner_text().strip(), "80")
            self.assertEqual(page.locator(".prow .carry").inner_text().strip(), "Carry 0")
            # Pending 10 + 2 -> Ctrl+Shift+L evaluates 12 silently and records ONLY '12 RCL 1' (Finding 2).
            page.evaluate("S.hist=[]; run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,carry:false}); for (const k of ['1','0','+','2']) run(k);")
            page.keyboard.press("Control+Shift+L")
            self.assertEqual(page.locator(".res").inner_text().strip(), "24")
            self.assertEqual(page.evaluate("S.hist.map(e => e[0])"), ["12 RCL 1"])
            self.assertTrue(page.evaluate("S.p.shiftArith && S.p.rotateCarry"))
            # Open menu owns keyboard: Ctrl+Shift+L does not bypass it, Escape restores focus (Finding 4).
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,carry:false}); for (const k of ['8','0']) run(k); render();")
            k30.focus()
            page.keyboard.press("Shift+F10")
            self.assertEqual(page.locator(".fly").count(), 1)
            page.keyboard.press("Control+Shift+L")
            self.assertEqual(page.locator(".fly").count(), 1)
            self.assertEqual(page.locator(".res").inner_text().strip(), "80")
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".fly").count(), 0)
            self.assertEqual(page.evaluate("document.activeElement?.dataset?.k"), "ROL")
            # Pending 8 / 0 -> Ctrl+Shift+L stops on div-by-zero without injecting 1.
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,carry:false}); for (const k of ['8','\u00f7','0']) run(k);")
            page.keyboard.press("Control+Shift+L")
            self.assertEqual(page.locator(".res").inner_text().strip(), "Cannot divide by zero")
            # Unified error-state refusal: F3/F4 ignored and preferences preserved across recovery.
            page.keyboard.press("F3")
            page.keyboard.press("F4")
            self.assertTrue(page.evaluate("S.p.shiftArith && S.p.rotateCarry"))
            k30.click(button="right")
            self.assertTrue(page.get_by_role("menuitem", name="Rotate left 1 bit through carry").is_disabled())
            page.keyboard.press("Escape")
            page.evaluate("run('C');")
            self.assertTrue(page.evaluate("S.p.shiftArith && S.p.rotateCarry"))
            # Bits view refuses F3/F4 with quiet notice on secondary expression line, keeps > / L / R working (Finding 3).
            page.get_by_role("button", name="Bits", exact=True).click()
            page.keyboard.press("F3")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Switch to Keypad to change shift mode")
            self.assertTrue(page.evaluate("S.p.shiftArith && S.p.rotateCarry"))
            page.evaluate("run('C'); Object.assign(S.p,{bits:8,signed:false,base:16,carry:false});")
            for ch in ("8", "0", ">", "1", "="):
                page.keyboard.press(ch)
            self.assertEqual(page.locator(".res").inner_text().strip(), "C0")
            browser.close()

    def test_scientific_undo_negative_mutations(self):
        state = "scientific-undo"
        layout = self.layouts[state]
        for theme in ("dark", "light"):
            frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-{theme}.png").convert("RGB"))
            self.assertIsNone(self.check.compare_frame(frame, frame, layout))
            # 1. Erased Undo or Redo symbol must be rejected.
            for label in ("Undo", "Redo"):
                idx = next(i for i, it in enumerate(layout["items"]) if it.get("name") == label)
                sym = layout["items"][idx + 1]
                self.assertEqual(sym["name"], "symbol")
                sx, sy, sw, sh = (int(round(v)) for v in sym["box"])
                erased = frame.copy()
                bg = tuple(int(c) for c in np.median(erased[max(0, sy - 4):sy, sx:sx + sw].reshape(-1, 3), axis=0))
                erased[sy:sy + sh, sx:sx + sw] = bg
                self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
                # 2. Displaced symbol in layout must be rejected.
                moved = copy.deepcopy(layout)
                moved["items"][idx + 1]["box"][0] += 2
                self.assertIsNotNone(self.check.compare_layout(layout, moved))
            # 3. Erased "= 32.5" preview text must be rejected.
            preview_item = next(i for i in layout["items"] if i.get("text") == "= 32.5")
            px, py, pw, ph = (int(round(v)) for v in preview_item["box"])
            erased_prev = frame.copy()
            pbg = tuple(int(c) for c in np.median(erased_prev[py:py + ph, px:px + 40].reshape(-1, 3), axis=0))
            erased_prev[py:py + ph, px:px + pw] = pbg
            self.assertIsNotNone(self.check.compare_frame(frame, erased_prev, layout))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_scientific_undo_redo_html_interactive(self):
        from playwright.sync_api import sync_playwright
        page_path = (ROOT / "design/calculator.html").as_uri()
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.goto(page_path)
            page.evaluate("demo(); go('Scientific'); S.sci=''; S.done=false; S.deg=true; S.preview=true; S.sciUndo=[]; S.sciRedo=[]; render();")
            undo_btn = page.get_by_role("button", name="Undo", exact=True)
            redo_btn = page.get_by_role("button", name="Redo", exact=True)
            # Empty stacks: disabled with explicit reason and Ctrl+Shift+Z advertised on Redo.
            self.assertTrue(undo_btn.is_disabled())
            self.assertTrue(redo_btn.is_disabled())
            self.assertEqual(undo_btn.get_attribute("title"), "Undo (Ctrl+Z): Nothing to undo")
            self.assertEqual(redo_btn.get_attribute("title"), "Redo (Ctrl+Y, Ctrl+Shift+Z): Nothing to redo")
            # Typing, Ctrl+K (pi), DEG/RAD toggle, and = record exact operation labels.
            page.get_by_role("button", name="2", exact=True).click()
            page.get_by_role("button", name="+", exact=True).click()
            page.keyboard.press("Control+k")
            self.assertIn("\u03c0", page.locator(".res").inner_text())
            page.get_by_role("button", name="Switch degrees and radians").click()
            self.assertEqual(undo_btn.get_attribute("title"), "Undo angle change (Ctrl+Z)")
            page.get_by_role("button", name="=", exact=True).click()
            self.assertEqual(undo_btn.get_attribute("title"), "Undo calculation (Ctrl+Z)")
            self.assertTrue(redo_btn.is_disabled())
            # Undo & Redo transfer exact operation labels both ways and advertise Ctrl+Shift+Z.
            undo_btn.click()
            self.assertEqual(undo_btn.get_attribute("title"), "Undo angle change (Ctrl+Z)")
            self.assertEqual(redo_btn.get_attribute("title"), "Redo calculation (Ctrl+Y, Ctrl+Shift+Z)")
            self.assertFalse(redo_btn.is_disabled())
            undo_btn.click()
            self.assertEqual(redo_btn.get_attribute("title"), "Redo angle change (Ctrl+Y, Ctrl+Shift+Z)")
            page.keyboard.press("Control+Shift+Z")
            self.assertEqual(undo_btn.get_attribute("title"), "Undo angle change (Ctrl+Z)")
            self.assertEqual(redo_btn.get_attribute("title"), "Redo calculation (Ctrl+Y, Ctrl+Shift+Z)")
            # 4-item Scientific result context menu: Copy, sep, Undo, Redo with descriptions.
            res = page.locator(".res")
            res.click(button="right")
            self.assertEqual(page.locator(".fly [role=menuitem]").count(), 3)
            self.assertEqual(page.locator(".fly hr").count(), 1)
            redo_item = page.locator(".fly [role=menuitem]", has_text="Redo calculation")
            self.assertEqual(redo_item.get_attribute("aria-description"), "Redo calculation (Ctrl+Y, Ctrl+Shift+Z)")
            redo_item.click()
            self.assertEqual(page.locator(".fly").count(), 0)
            self.assertEqual(undo_btn.get_attribute("title"), "Undo calculation (Ctrl+Z)")
            self.assertTrue(redo_btn.is_disabled())
            res.focus()
            page.keyboard.press("Shift+F10")
            self.assertTrue(page.locator(".fly [role=menuitem]", has_text="Redo").is_disabled())
            self.assertEqual(
                page.locator(".fly [role=menuitem]", has_text="Redo").get_attribute("aria-description"),
                "Redo (Ctrl+Y, Ctrl+Shift+Z): Nothing to redo",
            )
            page.keyboard.press("Escape")
            # Unified time-ordered history table: every change against every undo/redo route.
            page.get_by_role("button", name="History and memory").click()
            page.get_by_role("button", name="Memory", exact=True).click()
            page.get_by_role("button", name="MS", exact=True).click()
            mem_seed = page.evaluate("S.mem[0]")
            def run_change(kind):
                if kind == "typing":
                    page.locator(".grid button[data-k='1']").click()
                    return "typing"
                if kind == "calculation":
                    page.locator(".grid button[data-k='+']").click()
                    page.locator(".grid button[data-k='2']").click()
                    page.locator(".grid button[data-k='=']").click()
                    return "calculation"
                if kind == "delete":
                    page.locator(".grid button[data-k='⌫']").click()
                    return "delete"
                if kind == "clear":
                    page.locator(".grid button[data-k='C']").click()
                    return "clear"
                if kind == "angle":
                    page.get_by_role("button", name="Switch degrees and radians").click()
                    return "angle change"
                if kind == "memory_add":
                    page.locator(".list .ent").first.hover()
                    page.locator(".list .ent button[title='Add to memory entry']").first.click()
                    return "memory add"
                if kind == "memory_sub":
                    page.locator(".list .ent").first.hover()
                    page.locator(".list .ent button[title='Subtract from memory entry']").first.click()
                    return "memory subtract"
                if kind == "keypad_mplus_empty":
                    page.evaluate("memClear(); render();")
                    page.locator(".mem button", has_text="M+").click()
                    return "memory add"
                if kind == "keypad_mminus_empty":
                    page.evaluate("memClear(); render();")
                    page.locator(".mem button", has_text="M−").click()
                    return "memory subtract"
                raise AssertionError(kind)
            def do_undo(route):
                if route == "toolbar":
                    undo_btn.click()
                elif route == "menu":
                    res.click(button="right")
                    page.locator(".fly [role=menuitem]", has_text="Undo").click()
                elif route == "ctrl_z":
                    page.keyboard.press("Control+z")
                else:
                    raise AssertionError(route)
            def do_redo(route):
                if route == "toolbar":
                    redo_btn.click()
                elif route == "menu":
                    res.click(button="right")
                    page.locator(".fly [role=menuitem]", has_text="Redo").click()
                elif route == "ctrl_y":
                    page.keyboard.press("Control+y")
                elif route == "ctrl_shift_z":
                    page.keyboard.press("Control+Shift+Z")
                else:
                    raise AssertionError(route)
            # Full Cartesian product: every change kind x every undo route x every redo route.
            kinds = ["typing", "calculation", "delete", "clear", "angle", "memory_add", "memory_sub",
                     "keypad_mplus_empty", "keypad_mminus_empty"]
            u_routes = ["toolbar", "menu", "ctrl_z"]
            r_routes = ["toolbar", "menu", "ctrl_y", "ctrl_shift_z"]
            page.evaluate("S.sci=''; S.done=false; S.sciUndo=[]; S.sciRedo=[]; render();")
            for kind in kinds:
                for idx in range(len(r_routes)):
                    u_route = u_routes[idx % len(u_routes)]
                    r_route = r_routes[idx]
                    if kind in ("memory_add", "memory_sub") and page.evaluate("S.mem.length") == 0:
                        page.get_by_role("button", name="MS", exact=True).click()
                    if kind == "calculation":
                        page.locator(".grid button[data-k='1']").click()
                        page.locator(".grid button[data-k='+']").click()
                        page.locator(".grid button[data-k='2']").click()
                        before = page.evaluate("[S.sci, S.sciRes, S.done, S.deg, S.mem[0] ?? null]")
                        page.locator(".grid button[data-k='=']").click()
                        label = "calculation"
                    else:
                        if kind in ("delete", "clear"):
                            page.locator(".grid button[data-k='9']").click()
                        elif kind in ("keypad_mplus_empty", "keypad_mminus_empty"):
                            page.evaluate("S.sciRes='5'; memClear(); render();")
                        before = page.evaluate("[S.sci, S.sciRes, S.done, S.deg, S.mem[0] ?? null]")
                        label = run_change(kind)
                    after = page.evaluate("[S.sci, S.sciRes, S.done, S.deg, S.mem[0] ?? null]")
                    self.assertEqual(undo_btn.get_attribute("title"), f"Undo {label} (Ctrl+Z)")
                    self.assertFalse(undo_btn.is_disabled())
                    do_undo(u_route)
                    self.assertEqual(page.evaluate("[S.sci, S.sciRes, S.done, S.deg, S.mem[0] ?? null]"), before)
                    self.assertEqual(redo_btn.get_attribute("title"), f"Redo {label} (Ctrl+Y, Ctrl+Shift+Z)")
                    do_redo(r_route)
                    self.assertEqual(page.evaluate("[S.sci, S.sciRes, S.done, S.deg, S.mem[0] ?? null]"), after)
            # F4: MS prepend after M+ keeps stable Memory entry ID so Undo restores the original entry, not MS.
            page.evaluate("memClear(); S.sciUndo=[]; S.sciRedo=[]; S.sciRes='5'; render();")
            page.get_by_role("button", name="MS", exact=True).click()
            page.locator(".mem button", has_text="M+").click()
            self.assertEqual(page.evaluate("S.mem"), ["10"])
            page.evaluate("S.sciRes='99'; render();")
            page.get_by_role("button", name="MS", exact=True).click()
            self.assertEqual(page.evaluate("S.mem"), ["99", "10"])
            undo_btn.click()
            self.assertEqual(page.evaluate("S.mem"), ["99", "5"])
            redo_btn.click()
            self.assertEqual(page.evaluate("S.mem"), ["99", "10"])
            # F13 + completion gap 1: Non-activating 450 ms touch/pen hold and final cancellation.
            page.evaluate("S.sciUndo=[]; S.sciRedo=[]; S.sci='7'; S.done=false; render();")
            page.locator(".grid button[data-k='8']").click()
            undo_depth = page.evaluate("S.sciUndo.length")
            for ptype in ("touch", "pen"):
                for label_name, want_sub in (("Undo", "Undo typing (Ctrl+Z)"), ("Redo", "Nothing to redo")):
                    btn = page.locator(f".nav button[aria-label='{label_name}']")
                    box = btn.bounding_box()
                    cx, cy = box["x"] + box["width"] / 2, box["y"] + box["height"] / 2
                    # Move out before 450 ms cancels without showing tooltip.
                    page.evaluate("""([x, y, pt]) => {
                        const nav = document.querySelector('.nav');
                        nav.dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, bubbles:true}));
                        document.dispatchEvent(new PointerEvent('pointermove', {clientX:x+40, clientY:y, pointerType:pt, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    # Hold >= 450 ms opens tooltip and suppresses even a 50 ms delayed compatibility click on release.
                    page.evaluate("""([x, y, pt]) => {
                        const nav = document.querySelector('.nav');
                        nav.dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:1, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    tip = page.locator("[role=tooltip]")
                    self.assertEqual(tip.count(), 1)
                    self.assertIn(want_sub, tip.inner_text())
                    page.evaluate("document.querySelector('[role=tooltip]')._s39_id = 1")
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:1, bubbles:true}));
                    }""", [cx, cy, ptype])
                    self.assertEqual(page.evaluate("document.querySelector('[role=tooltip]')?._s39_id"), 1)
                    page.wait_for_timeout(50)
                    page.evaluate("""(name) => {
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", label_name)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    page.keyboard.press("Escape")
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    if label_name == "Undo":
                        # After long-press release + Escape, Tab+Enter undoes and Tab+Space redoes immediately.
                        page.evaluate("document.activeElement?.blur?.()")
                        found_undo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Undo":
                                found_undo = True
                                break
                        self.assertTrue(found_undo)
                        page.keyboard.press("Enter")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
                        found_redo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Redo":
                                found_redo = True
                                break
                        self.assertTrue(found_redo)
                        page.keyboard.press("Space")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                        # Hold >= 450 ms + pointerup with NO click: Tab+Enter still executes Undo on first press.
                        page.evaluate("""([x, y, pt]) => {
                            document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:2, bubbles:true}));
                        }""", [cx, cy, ptype])
                        page.wait_for_timeout(480)
                        self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                        page.evaluate("""([x, y, pt]) => {
                            document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:2, bubbles:true}));
                        }""", [cx, cy, ptype])
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                        page.evaluate("document.activeElement?.blur?.()")
                        found_undo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Undo":
                                found_undo = True
                                break
                        self.assertTrue(found_undo)
                        page.keyboard.press("Enter")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
                        found_redo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Redo":
                                found_redo = True
                                break
                        self.assertTrue(found_redo)
                        page.keyboard.press("Space")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Escape while contact is still down: release + immediate click neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:3, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.keyboard.press("Escape")
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt, name]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:3, bubbles:true}));
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", [cx, cy, ptype, label_name])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Escape while contact is still down: release + 50 ms delayed click neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:31, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.keyboard.press("Escape")
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:31, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(50)
                    page.evaluate("""(name) => {
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", label_name)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Blur while contact is still down: release + immediate click neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:4, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.evaluate("window.dispatchEvent(new Event('blur'));")
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt, name]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:4, bubbles:true}));
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", [cx, cy, ptype, label_name])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Blur while contact is still down: release + 50 ms delayed click neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:41, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.evaluate("window.dispatchEvent(new Event('blur'));")
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:41, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(50)
                    page.evaluate("""(name) => {
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", label_name)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Pre-450 ms Escape cancels pending hold timer and suppresses click on release.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:5, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.keyboard.press("Escape")
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt, name]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:5, bubbles:true}));
                        const b = document.querySelector(`.nav button[aria-label='${name}']`);
                        if (b && !b.disabled) b.click();
                    }""", [cx, cy, ptype, label_name])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # pointercancel dismisses tooltip and release neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:6, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointercancel', {clientX:x, clientY:y, pointerType:pt, pointerId:6, bubbles:true}));
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x, clientY:y, pointerType:pt, pointerId:6, bubbles:true}));
                    }""", [cx, cy, ptype])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    if label_name == "Undo":
                        self.assertFalse(page.evaluate("!!document.querySelector('.nav button[aria-label=\"Undo\"]')?._suppress"))
                        # After pointercancel, Tab to Undo and Enter executes Undo on first press, then Tab to Redo + Space restores.
                        page.evaluate("document.activeElement?.blur?.()")
                        found_undo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Undo":
                                found_undo = True
                                break
                        self.assertTrue(found_undo)
                        page.keyboard.press("Enter")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
                        found_redo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Redo":
                                found_redo = True
                                break
                        self.assertTrue(found_redo)
                        page.keyboard.press("Space")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                        # After Escape during hold with NO release click, Tab to Undo + Enter still executes immediately.
                        page.evaluate("""([x, y, pt]) => {
                            document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:7, bubbles:true}));
                        }""", [cx, cy, ptype])
                        page.wait_for_timeout(480)
                        self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                        page.keyboard.press("Escape")
                        self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                        page.evaluate("document.activeElement?.blur?.()")
                        found_undo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Undo":
                                found_undo = True
                                break
                        self.assertTrue(found_undo)
                        page.keyboard.press("Enter")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
                        found_redo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Redo":
                                found_redo = True
                                break
                        self.assertTrue(found_redo)
                        page.keyboard.press("Space")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    # Moving outside button AFTER discovery closes tooltip immediately and release neither reopens nor activates.
                    page.evaluate("""([x, y, pt]) => {
                        document.querySelector('.nav').dispatchEvent(new PointerEvent('pointerdown', {clientX:x, clientY:y, pointerType:pt, pointerId:8, bubbles:true}));
                    }""", [cx, cy, ptype])
                    page.wait_for_timeout(480)
                    self.assertEqual(page.locator("[role=tooltip]").count(), 1)
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointermove', {clientX:x+40, clientY:y, pointerType:pt, pointerId:8, bubbles:true}));
                    }""", [cx, cy, ptype])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    page.evaluate("""([x, y, pt]) => {
                        document.dispatchEvent(new PointerEvent('pointerup', {clientX:x+40, clientY:y, pointerType:pt, pointerId:8, bubbles:true}));
                    }""", [cx, cy, ptype])
                    self.assertEqual(page.locator("[role=tooltip]").count(), 0)
                    self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
                    if label_name == "Undo":
                        page.evaluate("document.activeElement?.blur?.()")
                        found_undo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Undo":
                                found_undo = True
                                break
                        self.assertTrue(found_undo)
                        page.keyboard.press("Enter")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
                        found_redo = False
                        for _ in range(20):
                            page.keyboard.press("Tab")
                            if page.evaluate("document.activeElement?.getAttribute('aria-label')") == "Redo":
                                found_redo = True
                                break
                        self.assertTrue(found_redo)
                        page.keyboard.press("Space")
                        self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
            # Subsequent normal click on Undo still works cleanly.
            undo_btn.click()
            self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth - 1)
            redo_btn.click()
            self.assertEqual(page.evaluate("S.sciUndo.length"), undo_depth)
            # Closing/reopening pane and focus changes add nothing and keep the single history intact.
            depth_before = page.evaluate("S.sciUndo.length")
            page.get_by_role("button", name="Memory", exact=True).focus()
            page.get_by_role("button", name="History and memory").click()
            page.get_by_role("button", name="History and memory").click()
            self.assertEqual(page.evaluate("S.sciUndo.length"), depth_before)
            self.assertFalse(undo_btn.is_disabled())
            browser.close()

    def test_clipboard_pending_negative_mutations(self):
        state = "clipboard-pending"
        layout = self.layouts[state]
        label = "Copying\u2026 Press Esc to cancel"
        item = next(i for i in layout["items"] if i.get("text") == label)
        px, py, pw, ph = (int(round(v)) for v in item["box"])
        for theme in ("dark", "light"):
            frame = np.asarray(self.check.Image.open(self.check.FRAMES / f"{state}-{theme}.png").convert("RGB"))
            self.assertIsNone(self.check.compare_frame(frame, frame, layout))
            # 1. Erased indicator text must be rejected.
            erased = frame.copy()
            bg = tuple(int(c) for c in np.median(erased[py:py + ph, px:px + 40].reshape(-1, 3), axis=0))
            erased[py:py + ph, px:px + pw] = bg
            self.assertIsNotNone(self.check.compare_frame(frame, erased, layout))
            # 2. Displaced indicator box in layout must be rejected.
            moved = copy.deepcopy(layout)
            idx = next(i for i, it in enumerate(moved["items"]) if it.get("text") == label)
            moved["items"][idx]["box"][1] += 2
            self.assertIsNotNone(self.check.compare_layout(layout, moved))

    @unittest.skipUnless(importlib.util.find_spec("playwright"), "needs Playwright")
    def test_clipboard_pending_html_interactive(self):
        from playwright.sync_api import sync_playwright
        html_path = ROOT / "design/calculator.html"
        page_uri = html_path.as_uri()
        copy_label = "Copying\u2026 Press Esc to cancel"
        paste_label = "Pasting\u2026 Press Esc to cancel"
        install_adapter = """() => {
            window.__clipCalls = [];
            window.__clipAdapter = {
                writeText(text) {
                    return new Promise((resolve, reject) => {
                        window.__clipCalls.push({op: 'copy', text: String(text), resolve, reject});
                    });
                },
                readText() {
                    return new Promise((resolve, reject) => {
                        window.__clipCalls.push({op: 'paste', text: null, resolve, reject});
                    });
                }
            };
        }"""
        with sync_playwright() as play:
            browser = play.chromium.launch(args=["--disable-lcd-text", "--font-render-hinting=none"])
            page = browser.new_page(viewport={"width": 1000, "height": 1000})
            page.clock.install(time=1000)
            page.goto(page_uri)
            page.clock.pause_at(10_000)
            page.evaluate(install_adapter)

            # Standard: fast (< 250 ms) copy via result click shows zero pending flash.
            page.evaluate("setState('Standard')")
            key_tops = page.evaluate("[...document.querySelectorAll('.grid button')].map(b => b.getBoundingClientRect().top)")
            page.locator(".res").click()
            self.assertEqual(page.evaluate("window.__clipCalls.length"), 1)
            self.assertEqual(page.evaluate("window.__clipCalls[0].text"), "1435.20")
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.clock.run_for(50)
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.evaluate("window.__clipCalls[0].resolve()")
            page.clock.run_for(30)
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copied")

            # Standard: slow copy (>= 250 ms) shows indicator at exact 250 ms without moving keys or overflowing.
            page.locator(".res").click()
            page.clock.run_for(249)
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.clock.run_for(1)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            self.assertEqual(page.evaluate("[...document.querySelectorAll('.grid button')].map(b => b.getBoundingClientRect().top)"), key_tops)
            self.assertTrue(page.evaluate("(() => { const e = document.querySelector('.expr'); return parseFloat(getComputedStyle(e).fontSize) === 15 && e.scrollWidth <= e.clientWidth; })()"))

            # Supersession via Ctrl+C resets the 250 ms delay and ignores stale resolution.
            page.keyboard.press("Control+c")
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.evaluate("window.__clipCalls[1].resolve()")
            page.clock.run_for(80)
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), "Copied")
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.clock.run_for(220)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)

            # Typing during pending copy updates operand while keeping indicator.
            page.get_by_role("button", name="9", exact=True).click()
            self.assertEqual(page.locator(".res").inner_text().strip(), "9")
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)

            # Escape after 250 ms shows "Copy cancelled" and preserves operand without running C.
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copy cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "9")

            # Escape before 250 ms cancels silently and preserves operand.
            page.keyboard.press("Control+c")
            page.clock.run_for(80)
            page.keyboard.press("Escape")
            page.clock.run_for(240)
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), copy_label)
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), "Copy cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "9")

            # Standard: slow paste via Ctrl+V + Escape after 250 ms preserves operand.
            page.keyboard.press("Control+v")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), paste_label)
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Paste cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "9")

            # Standard: editing during pending paste cancels pending paste silently and ignores stale paste.
            idx = page.evaluate("window.__clipCalls.length")
            page.keyboard.press("Control+v")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), paste_label)
            page.get_by_role("button", name="5", exact=True).click()
            self.assertEqual(page.locator(".res").inner_text().strip(), "95")
            self.assertNotEqual(page.locator(".expr").inner_text().strip(), paste_label)
            page.evaluate(f"window.__clipCalls[{idx}].resolve('999')")
            page.clock.run_for(30)
            self.assertEqual(page.locator(".res").inner_text().strip(), "95")

            # History pane Copy entry point goes through the unified adapter.
            page.evaluate("setState('History pane')")
            idx = page.evaluate("window.__clipCalls.length")
            first_ent = page.locator(".list .ent").first
            first_ent.hover()
            first_ent.get_by_role("button", name="Copy", exact=True).click()
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.evaluate(f"window.__clipCalls[{idx}].resolve()")
            page.clock.run_for(30)
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copied")

            # Memory pane Copy entry point goes through the unified adapter.
            page.evaluate("setState('Memory actions')")
            idx = page.evaluate("window.__clipCalls.length")
            first_mem = page.locator(".list .ent").first
            first_mem.get_by_role("button", name="Copy", exact=True).click()
            self.assertEqual(page.evaluate(f"window.__clipCalls[{idx}].text"), "1435.20")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.evaluate(f"window.__clipCalls[{idx}].resolve()")
            page.clock.run_for(30)
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copied")

            # Scientific: Result menu Copy, Escape menu precedence, Ctrl+V paste, and error state restoration.
            page.evaluate("setState('Scientific')")
            idx = page.evaluate("window.__clipCalls.length")
            page.locator(".res").click(button="right")
            page.locator(".fly [role=menuitem]", has_text="Copy").click()
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.locator(".res").click(button="right")
            self.assertEqual(page.locator(".fly").count(), 1)
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".fly").count(), 0)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copy cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "32.5")

            idx = page.evaluate("window.__clipCalls.length")
            page.keyboard.press("Control+v")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), paste_label)
            page.evaluate(f"window.__clipCalls[{idx}].resolve('2+3')")
            page.clock.run_for(30)
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Pasted")
            self.assertEqual(page.locator(".res").inner_text().strip(), "2+3")

            page.evaluate("setState('Scientific error')")
            page.keyboard.press("Control+c")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            self.assertFalse(page.evaluate("document.querySelector('.expr').classList.contains('sci-err')"))
            self.assertTrue(page.evaluate("document.querySelector('.res').classList.contains('sci-err')"))
            page.keyboard.press("Escape")
            page.evaluate("clearClipNotice(); render();")
            self.assertTrue(page.evaluate("document.querySelector('.expr').classList.contains('sci-err')"))
            self.assertTrue(page.locator(".expr .err-caret").count() == 1)

            # Programmer: base-row context Copy, Ctrl+C, Ctrl+V.
            page.evaluate("setState('Programmer')")
            idx = page.evaluate("window.__clipCalls.length")
            page.locator(".bases button").first.click(button="right")
            page.locator(".fly [role=menuitem]", has_text="Copy").click()
            self.assertEqual(page.evaluate(f"window.__clipCalls[{idx}].text"), "FF2A")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Copy cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "FF2A")

            page.keyboard.press("Control+v")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), paste_label)
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".expr").inner_text().strip(), "Paste cancelled")
            self.assertEqual(page.locator(".res").inner_text().strip(), "FF2A")

            # Keep on top: result click, Ctrl+C, Ctrl+V, whole-pixel shrink fits cleanly.
            page.evaluate("setState('Keep on top')")
            page.locator(".res").click()
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), copy_label)
            self.assertTrue(page.evaluate("(() => { const e = document.querySelector('.expr'); const fs = parseFloat(getComputedStyle(e).fontSize); return Number.isInteger(fs) && fs >= 11 && fs <= 15 && e.scrollWidth <= e.clientWidth; })()"))
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".res").inner_text().strip(), "1,435.20")
            page.keyboard.press("Control+v")
            page.clock.run_for(300)
            self.assertEqual(page.locator(".expr").inner_text().strip(), paste_label)
            self.assertTrue(page.evaluate("(() => { const e = document.querySelector('.expr'); const fs = parseFloat(getComputedStyle(e).fontSize); return Number.isInteger(fs) && fs >= 11 && fs <= 15 && e.scrollWidth <= e.clientWidth; })()"))
            page.keyboard.press("Escape")
            self.assertEqual(page.locator(".res").inner_text().strip(), "1,435.20")

            # Negative mutation 1 (in-memory): changing delay from 250 ms to 0 ms fails the pre-threshold check.
            src = html_path.read_text(encoding="utf-8")
            self.assertIn("const CLIP_PENDING_DELAY_MS=250", src)
            mut_delay = src.replace("const CLIP_PENDING_DELAY_MS=250", "const CLIP_PENDING_DELAY_MS=0", 1)
            mut_page = browser.new_page(viewport={"width": 1000, "height": 1000})
            mut_page.set_content(mut_delay)
            mut_page.evaluate(install_adapter)
            mut_page.evaluate("setState('Standard')")
            mut_page.keyboard.press("Control+c")
            mut_page.wait_for_timeout(50)
            self.assertEqual(mut_page.locator(".expr").inner_text().strip(), copy_label)
            mut_page.close()

            # Negative mutation 2 (in-memory): removing Escape pending-cancel guard causes Escape to run C and wipe operand.
            guard = "if(e.key==='Escape'&&clipReq){e.preventDefault();cancelClipPending(false);return}"
            self.assertIn(guard, src)
            mut_esc = src.replace(guard, "", 1)
            mut_page = browser.new_page(viewport={"width": 1000, "height": 1000})
            mut_page.set_content(mut_esc)
            mut_page.evaluate(install_adapter)
            mut_page.evaluate("setState('Standard')")
            mut_page.keyboard.press("Control+c")
            mut_page.wait_for_timeout(300)
            self.assertEqual(mut_page.locator(".expr").inner_text().strip(), copy_label)
            mut_page.keyboard.press("Escape")
            self.assertEqual(mut_page.locator(".res").inner_text().strip(), "0")
            mut_page.close()
            browser.close()

    def test_scientific_sdk_pin_contract(self):
        pin = json.loads((ROOT / "sdk.json").read_text(encoding="utf-8"))["commit"]
        self.assertRegex(pin, r"^[0-9a-f]{40}$")
        sdk_dir = ROOT.parent / "SDK"
        self.assertTrue(sdk_dir.is_dir(), f"missing SDK checkout at {sdk_dir}")
        self.assertEqual(list(self.check.symbols(sdk_dir, pin)), [])

        def read_sdk_header(rel):
            shown = subprocess.run(
                ["git", "-C", str(sdk_dir), "show", f"{pin}:{rel}"],
                capture_output=True, text=True, check=False,
            )
            if shown.returncode == 0:
                return shown.stdout
            head = subprocess.run(
                ["git", "-C", str(sdk_dir), "rev-parse", "HEAD"],
                capture_output=True, text=True, check=True,
            ).stdout.strip()
            self.assertEqual(head, pin, f"SDK checkout HEAD {head} != pinned {pin}")
            return (sdk_dir / rel).read_text(encoding="utf-8")

        contracts = {
            "ui/controls/menu.h": ("im_menu_sync_peers", "im_menu_restore_selection", "im_menu_create_peer"),
            "ui/controls/tooltip.h": ("im_tooltip_on_touch_hold", "IM_TOOLTIP_PLACE_BOTTOM", "im_tooltip_on_pointer_press", "im_tooltip_on_key_down", "im_tooltip_step_timers", "im_tooltip_paint", "im_tooltip_create_peer"),
            "ui/peer.h": ("im_peer_set_help_text", "IM_PEER_STATE_ENABLED", "im_peer_get_info"),
        }
        for rel, names in contracts.items():
            text = read_sdk_header(rel)
            for name in names:
                with self.subTest(header=rel, symbol=name):
                    self.assertIn(name, text)


if __name__ == "__main__":
    unittest.main()
