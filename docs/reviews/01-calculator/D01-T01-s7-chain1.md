## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-16T22:49:01Z
- Candidate: 1f3b4c92eb3cf9d99a49eb445a178b9e577ff2cc
- Effort: medium
- Lenses: plan
- Lines: 14
- Digest: 3c461de84cf5249d

1. **P2.** The approved B1 comparison has no reproducible input. §7 lines 246 and 251 require `approved-B1/` without identifying its location, revision or retrieval method. Path: A builder verifying a new SDK pin cannot independently establish that its artwork is B1. Evidence: ran `find .. -iname approved-B1` and `git ls-tree -r --name-only 1f3b4c92eb3cf9d99a49eb445a178b9e577ff2cc | grep -i approved-B1`, both returned nothing. Identify the authoritative approval artifacts and their verified digests. Require refusal when either approved size is missing or altered.

2. **P1.** Reference regeneration can destroy the frozen baseline. §7 lines 250, 263 and 268 allow replacing approved assets without defining recoverable publication or failure handling. Path: A disk-full condition, file lock or interruption during the twelve-frame refresh leaves a mixed or incomplete reference set. Evidence: traced `design/SPEC.md:13,68-73`, which requires intact originals and frozen references, and `tools/check_frames.py:133`, which reads those paths directly. Extend the threat model and checkpoint to preserve the originals, validate all twelve fresh captures before publication, reject unrelated pixel changes and prove recovery from failed writes without accepting partial output.

3. **P2.** The offline preview has no hold or cancellation implementation. §7 lines 251, 254, 261 and 263 require repeat behavior but prescribe only artwork replacement for the preview. Path: A user holds Backspace or drags outside the key before releasing. Evidence: traced `design/calculator.html:95-96,164-165,172-179`. The button uses `onclick` and has no hold timer or cancellation handler. Add preview pointer and touch repeat, cancellation, suppression of the trailing click and interaction tests covering both themes.

4. **P2.** The interaction checkpoint can pass without working repeat. §7 lines 251, 265 and 268 do not require observable intermediate deletion assertions. Path: A Windows user holds Backspace and receives only one deletion on release. Evidence: traced `tests/standard_tests.c:134-148`. The test forces one deadline and checks the result only after release. A release-only implementation produces the same result. Require assertions before the deadline, after at least two repeat ticks, after release and after cancellation during an active repeat. Include pointer and touch, and verify subsequent ticks cannot delete another digit.

5. **P2.** The isolated visual checkpoint lacks coverage of interactive key states. §7 lines 251, 265 and 268 require scaled light and dark captures without requiring pressed, hovered, focused or high-contrast glyph checks. Path: A user presses or keyboard-focuses Backspace, or uses Windows high contrast, and the replacement glyph disappears, clips or loses its state treatment. Evidence: traced `design/SPEC.md:50,73` and `src/paint.c:131-151`. The production painter applies distinct state-dependent drawing after choosing the key content. Exercise those states against the production key and require correct glyph placement, contrast, focus and press treatment independently of §3 full-window acceptance.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention
