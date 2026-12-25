# D01 T02 §16: Scientific

## Plan self-check:

1. Every `Done when:` and `**Test checkpoint:**` can fail: `check_native.py "Scientific"` fails on a 1 px element shift in either theme; `tests/engine_tests.c` checks a 40-row unfinished expression table, exact `expr_eval_at` byte positions, `CALC_UNFINISHED` vs `CALC_SYNTAX`, auto-closing `(`, mid-expression caret edits, `root(x, n)` and every engine function, recall+edit+re-evaluate, and atomic paste refusal; `tests/standard_tests.c` checks live caret click/keyboard navigation, `DEG`/`RAD` switching, clipboard copy/paste refusal, History/Memory recall, scale, and contrast.
2. Refusal and recovery paths are explicit: `sci_paste_expression` validates atomically and refuses malformed, oversized, or deeply nested text with `s->text`, `s->caret`, `s->ans`, and `s->display` intact; `sci_equals` leaves `s->text` unchanged on any error or `CALC_MEMORY` while recording `s->error_pos` and moving `s->caret` to the failure site; `CALC_UNFINISHED` is distinguished from `CALC_SYNTAX`.
3. Spec vs engine discrepancy is named explicitly: `engine/func.c:558` (`num_root(x, n)`), `engine/expr.c:116`, and `tests/engine_tests.c` all define `root(x, n)` with radicand first and index second (`root(32,5)=2`, `root(27,3)=3`, `root(-8,3)=-2`), whereas `design/SPEC.md:127` writes `root(3, 8)`; the plan keeps the engine's documented API order rather than silently inverting it.
4. External APIs and repository paths were verified on disk: `engine/expr.h`, `engine/expr.c`, `engine/func.c:558`, `engine/layout.c` (`PAD_SCI`, 42 scientific keys + 5 memory keys = 47), `src/standard.h`, `src/paint.c:159` (`PAGE_ACTION` already uses `p->colors.accent`), `src/window.c`, `src/clipboard.c`, `src/side_pane.c`, `src/capture.c`, `CMakeLists.txt`, and `design/layout.json` (`scientific` `474 x 528`, 58 items).
5. SDK readiness is verified: `python3 -B tools/sdk_ready.py --pinned text` exits 0 on pinned SDK `5e17f2fedfd8`.
6. Existing formats and contracts remain compatible: `HistoryEntry`, `Memory`, `Standard` (`PAD_STD`, `PAD_SMALL`), `SMALL_PAGE`, and `design/layout.json` stay intact; raising `RESULT` from `29` to `47` keeps every existing control constant coherent across `src/standard.h`, `src/standard.c`, `src/paint.c`, and `tests/standard_tests.c`.
7. Validation and edge cases are explicitly covered: UTF-8 multi-byte operators/signs (`π`, `√`, `×`, `÷`, `−`, `²`) during caret movement/insertion/deletion, `SCI_MAX_DEPTH` (`100`), `SCI_MAX_EXPRESSION`, auto-closing `(` overflowing `SCI_MAX_EXPRESSION`, empty expression, trailing operators, unmatched `)`, division by zero, undefined domain errors, and `CALC_MEMORY` rollback.
8. Concurrency and mutation safety: all Scientific UI and engine state runs on the window thread with no background writers or new disk files; clipboard exchange reuses `src/clipboard.c` busy retry and error reporting with no real clipboard writes in capture.
9. Cross-platform and OS edge cases: engine code (`engine/expr.c`) uses no floating point and no system calls; UI layout scales across 100 to 300 percent DPI, text scaling, and all four High Contrast themes; `side_pane.c` docks at `row.min_width + 240` (`714` DIP) or uses the 62 percent bottom overlay.
10. Threat-model and filesystem safety: pasted expressions, history entries, and keyboard text are treated as untrusted bounded byte sequences; `src/scientific.c` performs no filesystem access.
11. Every non-`Commit:` checklist item maps directly to concrete source files, tests, and observable behavior without stubs or fixture-only rendering.
12. `src/capture.c` `--design-state scientific` executes real engine calls (`sin(30)+√(16)×2^3 =` and `32.5` in `DEG`) rather than static fixture text.
13. Binding visual gate: Claude Opus Design Check runs on light/dark Scientific frames (including editing caret, error highlight, and `RAD` states) before stamping.

## Design check

### Round 1 (2026-12-25)

- Inputs: all 6 files opened (`fidelity-1-SPEC.md` through `render-2-scientific-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r1-verdict.md`). Zero render mismatches; all 3 findings are shared by the approved `design/frames/scientific-{light,dark}.png` (`DEG` bare cyan label, 5 memory buttons unaligned to 6 keypad columns, `2^3` caret in finished expression) and are logged in `docs/design-proposals.md`.

### Round 2 (2026-12-25)

- Inputs: all 6 files opened (`fidelity-1-SPEC.md` through `render-2-scientific-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r2-verdict.md`). Zero render mismatches; 2 remaining shared design-source notes (`tnum` equal-width `32.5` per `design/SPEC.md:63` and `=` row above `mod` per `design/SPEC.md:94`) logged in `docs/design-proposals.md`.

### Round 3 (2026-12-25)

- Inputs: all 6 files opened (`fidelity-1-SPEC.md` through `render-2-scientific-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r3-verdict.md`). Zero render mismatches; 1 remaining shared design-source note (power keys `x²`, `10ˣ`, `eˣ`, `xʸ` draw exponents in two styles) logged in `docs/design-proposals.md`.

### Round 4 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r4-verdict.md`). `render-1-scientific-light.png` and `render-2-scientific-dark.png` match cleanly; 4 findings on the new `scientific-edit` and `scientific-error` states: (1) `"Syntax error"` not listed in `design/SPEC.md:113` (fixed to `"Invalid input"` in `scientific_present`), (2) weak 10x2 px error bar (fixed to 3 px bar + translucent critical tint over faulty `+)` span), (3) caret touching `)` in error state, (4) caret jammed between `√` and `(` in edit state (both fixed by `scientific_paint_expression` opening an 8 DIP gap with 3 DIP clear on each side of the 2 DIP caret).

### Round 5 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r5-verdict.md`). `render-1-scientific-light.png`, `render-2-scientific-dark.png`, and the 3 px error bar + translucent critical tint over `+)` passed with zero findings. Three findings: (1) `"Invalid input"` wording is allowed by `design/SPEC.md:113` so the design source shares it (logged in `docs/design-proposals.md`); (2) caret sat too high (`y=[100..145]`, rising above digits and stopping short of bracket bottoms); (3) the 8 DIP gap created a 10 to 14 px visual hole that looked like a typed space (contradicting Round 4; fixed by removing the gap and overlaying a pixel-snapped 2 px caret vertically centered on glyph ink from `baseline - 0.78*font_size` to `baseline + 0.18*font_size`).

### Round 6 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r6-verdict.md`). `render-1-scientific-light.png`, `render-2-scientific-dark.png`, `render-5-scientific-error-light.png`, and `render-6-scientific-error-dark.png` ALL passed cleanly (including caret height `y=[108..147]`, error tint + 3 px bar over `+)`, and `+ | )` spacing). Two findings on `render-3/4` (`scientific-edit`): (1) caret after `√` touched the radical arm (`left_ink=278`, `caret=[279..280]`, `right_ink=282`; fixed by setting `letter_spacing = 0` while `!a->sci.finished` in `sci_fit_layout` so editing keeps natural breathing room while finished frames remain pixel-exact); (2) `√` renders thinner than Semibold neighbours because `SeleniumUI-Semibold.ttf` omits `U+221A` and falls back to `Argon-Regular.ttf` (logged in `docs/design-proposals.md`).

### Round 7 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r7-verdict.md`). `render-1`, `render-2`, `render-5`, and `render-6` all passed cleanly. Only `render-3` and `render-4` (`scientific-edit`) showed the caret touching `√`'s right arm (`left_ink=269`, `caret=[270..271]`, `right_ink=274`) because `Argon-Regular.ttf` `√` has `rsb=0.04 px` while `SeleniumUI-Semibold.ttf` `(` has `lsb=2.86 px`. Fixed at the owning layer via `caret_optical_offset()` using `im_font_glyph_metrics` to center the caret between adjacent glyph ink edges (`(next_lsb - prev_rsb) / 2`).

### Round 8 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r8-verdict.md`). Three findings: (1) `scientific-edit` caret `[271..272]` centered inside 4 px gap (`left_ink=269`, `right_ink=274`) still had only 1 px clear each side (fixed with uniform `+1 DIP` editing tracking and WinUI `1 DIP` caret width plus `(next_lsb - prev_rsb - style->letter_spacing) / 2` optical centering, without shifting text as caret moves); (2) `scientific-error` tint/underline covered `+)` instead of `+` only (fixed to mark only `+` when `)` follows a missing operand); (3) `"Invalid input"` sits above the expression rather than replacing the result as `design/SPEC.md:113` states (logged in `docs/design-proposals.md`).

### Round 9 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r9-verdict.md`). `render-1`, `render-2`, and the `+`-only error highlight + 3 px underline all passed verbatim. Asked for exact coordinates for the caret: 2 px wide, `#006a86` light / `#6be4fb` dark, `y = 108..147`, `x = 263..264` in `scientific-edit` and `x = 328..329` (+-1 px) in `scientific-error`. Fixed the sign in `caret_optical_offset()` (`+ style->letter_spacing` because `im_text_layout_build` on a prefix omits trailing `letter_spacing`) and restored `bar = 2 DIP`.

### Round 10 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: `DESIGN: findings` (raw output saved at `/mnt/r/scratch/s16-design-r10-verdict.md`). `render-1`, `render-2`, `render-5`, and `render-6` all passed cleanly (`scientific-error` caret `[327..328]` between `left_ink=323` and `right_ink=332`). Only `render-3` and `render-4` (`scientific-edit`) still showed ~1 px clear each side of the 2 px caret (`x=[263..264]`, `√` antialiased tip at `261`, `(` at `266`). Added adaptive minimum-clearance `caret_gap_info()` (`min_gap = bar + 5 DIP`, adding 3 px only when `natural_gap < min_gap`, leaving `scientific-error` unsplit and unchanged while giving `scientific-edit` 2+ full background pixels on both sides).

### Round 11 (2026-12-25)

- Inputs: all 10 files opened (`fidelity-1-SPEC.md` through `render-6-scientific-error-dark.png`).
- Verdict: **`DESIGN: clean`** (raw output saved at `/mnt/r/scratch/s16-design-r11-verdict.md`). Zero findings across all six Scientific renders (`scientific`, `scientific-edit`, `scientific-error` in both light and dark). Verified pixel geometry: `scientific-edit-light.png` caret `[261..262]` (w=2, h=40, y=[108..147]) with 3 pure background pixels (`236`) on each side (`258..260` and `263..265`); `scientific-error-light.png` caret `[327..328]` (w=2, h=40, y=[108..147]) between `left_ink=323` and `right_ink=332` with `+`-only tint and 3 px underline.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: agy
- Writer model: gemini-pro-orchestrator-neon
- Run: 2026-12-25T09:00:31Z
- Candidate: b993589236d93719812a8418183b45db58012110
- Effort: medium
- Lenses: plan
- Lines: 30
- Digest: bb86c5422b94a8b4

1. **P1.** Mid-expression recall can discard the calculation. §16 lines 697, 700 and submitted design line 22. Path: A user places the caret after `+` in `2+3` and recalls a memory value or another calculator’s result. Evidence: traced `engine/expr.c:406-418,465-483`. `needs_operand` examines the expression’s end, and `sci_recall` otherwise replaces the expression with `ans`. Require caret-aware operand insertion, preservation of both surrounding fragments, exact negative and fractional operands, and atomic refusal when insertion exceeds capacity. Test all recall sources.

2. **P1.** The existing equals path defeats the proposed error recovery. §16 line 701 and submitted design line 21. Path: A user presses equals with an incomplete expression such as `sin(30+`. Evidence: traced `engine/keys.c:55-70,98-99`. The keypad evaluation wrapper appends closing brackets to a copy and commits that copy even after a calculation error. The proposed changes to `sci_equals` alone cannot preserve the original input. Give one evaluator ownership of bracket completion and test the actual keypad and Enter paths, including unmatched closing brackets, capacity exhaustion and failure without history mutation.

3. **P1.** The new unfinished-expression state is incompatible with persistence. §16 lines 699-701 and submitted design line 21. Path: A user leaves an unfinished calculation and Calculator saves its state. Evidence: traced `engine/big.h:12`, `engine/store.c:193-218` and `engine/store.h:24`. The serializer limits errors to `CALC_SYNTAX`, excluding `CALC_UNFINISHED`, and already stores a separate caret. Reconcile the caret fields, accepted error values and display validation. Require round trips for editing, completed and erroneous expressions, including UTF-8 positions, exact Ans and angle. Assign the application restart proof explicitly to §22.

4. **P1.** Clipboard validation leaves external input and ambiguous numbers underspecified. §16 lines 689, 700 and submitted design lines 21-23. Path: A user pastes regional numbers, a copied exact fraction, a function with comma-separated arguments, or malformed and oversized external clipboard text. Evidence: traced `design/SPEC.md:113,120`, `engine/keys.c:45-52` and TODO lines 566-570. Define regional-number versus expression parsing precedence, exact fractional insertion with preserved precedence, malformed encoding and embedded-NUL refusal, length and nesting limits, and unchanged calculation on failure. Test successful paste as well as rejection, locked clipboard, copy failure and retry through the real clipboard commands.

5. **P2.** Caret editing conflicts with existing keypad deletion. §16 lines 697-698 and submitted design line 21. Path: A user presses CE or Backspace in the middle of a number or function. Evidence: traced `engine/keys.c:84-97`. Both operations inspect the final character while the proposed Backspace removes at the caret. The CE loop can cease making progress when the caret reaches zero and trailing digits remain. Replace these suffix-based operations with caret-aware commands. Define Delete as CE according to `design/SPEC.md:119`, resolve the proposed forward-delete binding, and test numeric entries, functions, UTF-8 signs and both boundaries.

6. **P2.** Increasing the global control limit breaks existing keyboard traversal. §16 lines 693, 697 and submitted design line 22. Path: A keyboard user tabs between Standard’s last key and the history pane after Scientific is added. Evidence: traced `src/standard.h:26`, `src/standard.c:355-356,677-680` and `src/side_pane.c:1394-1399`. Both directions assume `RESULT - 1` is the active page’s last key. Raising it to 47 makes that assumption false for Standard. Use the active keypad’s actual controls and test forward and reverse traversal, activation, focus restoration and arrow navigation on both pages.

7. **P2.** Function reachability does not prove correct operation. §16 lines 694, 698 and submitted design line 23. Path: A user operates the scientific keypad or types an equivalent expression. Evidence: traced `engine/layout.c:42-83`, `engine/expr.c:119,259-262` and `tests/engine_tests.c:1253`. Require expected expression and numerical results for every key and keyboard route, including percentage versus modulo, reciprocal, powers, factorial, implicit multiplication, constants and `root(x,n)` argument order. Verify Ctrl+K inserts π as mapped, without inventing an unsupported command palette.

8. **P2.** Post-equals and recovery transitions have no binding acceptance test. §16 lines 697-701 and submitted design lines 21-23. Path: A user finishes a calculation, continues with an operator, starts another with a digit, or corrects an error. Evidence: traced `design/SPEC.md:81,113` and `engine/expr.c:323-355,376-403`. Assert the expression moves above the result, the next digit starts fresh, operators continue from exact Ans, clearing and editing recover correctly, and unsuccessful evaluation preserves prior Ans and history. Include allocation and history-recording failures without inventing an expression position for a resource failure.

9. **P2.** Memory controls lack state and command proof. §16 lines 693-698 and submitted design lines 22-23. Path: A user opens Scientific with empty memory, stores a result, adds or subtracts a value, recalls it, or clears memory. Evidence: traced `design/layout.json:218-222`, `design/SPEC.md:119`, `engine/expr.c:486-498` and `src/standard.c:87-94`. Require MC/MR availability, MS/M+/M− arithmetic, their five keyboard shortcuts, shared-memory updates, invalid-expression refusal and immediate enabled-state refresh. Test empty, populated, full and error states.

10. **P2.** Angle retention can pass without proving the correct results or restored setting. §16 line 699 and submitted design lines 22-23. Path: A user changes DEG/RAD, recalls an expression recorded in the other mode, switches pages or restarts. Evidence: traced `engine/expr.c:319-321,449-462`, `design/SPEC.md:81,85` and TODO lines 808-809,882-883. Require independently known degree and radian answers, including inverse functions, preserved input, consistent indicator and evaluation mode, and explicit Settings and restart read-back tests under §§20 and 22.

11. **P2.** The threat model omits failures that the feature must survive. §16 line 689. Path: Calculator receives hostile clipboard text, runs out of memory, encounters a full disk or interrupted save, or loses pointer capture during editing. Evidence: traced `engine/expr.h:42-44`, `engine/expr.c:382-397`, `design/SPEC.md:130-132` and TODO lines 882-883. Add external input, allocation failure, interrupted and failed persistence, and input cancellation. Distinguish §16’s responsibility for preserving valid application state from §22’s file recovery responsibilities.

12. **P2.** The checkpoint accepts a static Scientific demonstration. §16 lines 693-694,697-701,704 and submitted design line 23. Path: A build renders the approved completed calculation but has broken editing, error positioning or input dispatch. Evidence: traced `design/layout.json:213-217`, `design/SPEC.md:138-149,159` and `tools/check_native.py:221-250`. The named frame contains only the completed DEG example. Make the engine and live interaction suites mandatory checkpoint commands. Require independently specified outcomes for all 40 unfinished cases, exact caret and error positions, successful middle edits, scrolling, pointer cancellation, repeat, keyboard focus, scale and contrast changes. Demonstrate that production regressions fail these tests. Retain the native frame comparison and pixel-displacement negative control.

13. **P3.** Error correction could beat Windows Calculator with fewer steps. §16 lines 697, 701 and submitted design line 22. Make the highlighted error immediately reachable for correction by keyboard and pointer, keep it visible in long expressions, and preserve the surrounding expression when correcting it. Measure recovery from an error in the middle of a long calculation without clearing or retyping unaffected terms.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention
