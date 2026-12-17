---
schema_version: 1
id: calculator-window
domain: 01-calculator
status: done
title: "TODO-01 -- Calculator Window"
---

# TODO-01 -- Calculator Window

> **Goal:** The finished engine gets its window, on Windows first.

> **Current state:** Measured 2026-11-23. `engine/` holds exact arithmetic, standard, scientific and programmer modes, history and units, with 104,756 checks after two reviews. `src/main.c` only starts it.

## Inputs

- `engine/engine.h`: what the window drives.
- -> XREF: D01 T02 §1 -- the approved design of 2026-12-17, which takes over every section here that was open
- [Approved Calculator design](../../design/SPEC.md), interactive preview and native pixel targets.
- Impossible SDK `docs/specs/2026-11-23-interface-and-apps-design.md`.
- For §§7 to 10 use the delivered SDK revision or a successor containing all prior adoptions. Verify green `build.yml` and a passing `python3 ../SDK/tools/app_build.py .` before committing a changed `sdk.json` separately. Verify the component independently. Full-window acceptance remains in §3.


## Outcome

- All four modes work on Windows by pointer, touch and keyboard.
- History and memory survive a restart.


**Adjacency:** all=not-applicable (a calculator keeps only its history and memory, owned by its own section)

**Adjacency rationale:** Settings beyond mode and angle unit get their own file when one is asked for.

## Implementation Order

| Order | Section | Deliverable | Depends On | Status |
| ----- | ------- | ----------- | ---------- | ------ |
| 1 | §1 | Keypad layout and key map | -- | [x] |
| 2 | §2 | Display fitting | -- | [x] |
| 3 | §7 | Backspace key | §1, §2 | [-] |
| 4 | §8 | Display typography | §1, §2 | [-] |
| 5 | §9 | Screen reader | §1, §2 | [-] |
| 6 | §10 | Windows 11 caption | §1, §2 | [-] |
| 7 | §3 | Standard parity | §1, §2, §7, §8, §9, §10 | [-] |
| 8 | §4 | History and memory | §3 | [-] |
| 9 | §5 | Other modes | §3, §4 | [-] |
| 10 | §6 | OS roadmap | §5 | [-] |

## 1. Keypad layout and key map

> **Started:** 2026-12-16T18:31:42Z

The three layouts as data: which key sits where, its label, its engine event and its keyboard shortcut. No window.

**Phase:** 1
**Needs:** none
**Surface:** no

**Threat model:** Native C for Windows and Impossible OS with Python 3 build tests on WSL. Immutable tables serve concurrent readers and each caller owns its engine state. No files, links, devices or interpreter input are opened by the keypad. Treat all keyboard codes, modes, indices, dimensions and DPI from the host as untrusted.

**Corrected 2026-12-16:** The original checklist left spacing, minimum size and key coverage implicit. Follow the explicit seven standard rows in `docs/os-roadmap.md` lines 19 to 25 and 119 over its conflicting 5 by 4 summary. Use the current exact engine APIs for all modes. Mode selectors, angle, base, width and bit controls belong to the windows in §3 and §5.

**Corrected 2026-12-16:** After plan review, use an independent row-by-row fixture for labels, actions and resulting state. Scientific keeps the numeric pad with the two function columns in roadmap order over five rows and the additional bottom keys. Scientific keys insert complete tokens or refuse without mutation, with recovery by backspace or clear. Programmer exposes LSR (the default for `>`) and ASR separately. Test 8-bit 80 hex shifted by one gives 40 and C0 respectively. Disable digits outside the base for both input paths even during errors. These layout and shortcut defaults can be changed in the tables and fixtures.

Test each required digit, decimal, operator, both Enter sources, edit key and shifted symbol independently. Reject unrelated modifiers. Scale the 40 px minimum upward and round the 2 px gap to nearest (ties up) with wide arithmetic. Test just below and at minimum, negative and maximum signed dimensions and extreme DPI. Publish the API through `engine/engine.h`, register both sources in `CMakeLists.txt` and invoke tests in `tests/engine_tests.c`. Verify a compiling action swap fails assertions.

**Build order:**

1. Write `engine/layout.c`. Done when: every engine event is reachable from a key in some layout.
2. Write the shortcut table. Done when: no two keys of one mode share a shortcut.

- [x] Describe the standard, scientific and programmer keypads in `engine/layout.c`. Done when: tests check the standard row order and labels, cover every StdKey and ProgKey in `engine/standard.h` and `engine/prog.h`, and exercise every scientific insertion and edit through `engine/expr.h` including the functions and constants in `docs/os-roadmap.md` lines 74 to 77. Cheaper substitute: positions written in the window.
- [x] Map keyboard input to keys in `engine/keys.c`, numeric keypad included. Done when: the main keyboard, numpad and pressed keys each produce 46 from 12 + 34 Enter, all shortcuts round trip uniquely per mode, unknown codes have no effect and the editing and programmer mappings match `docs/os-roadmap.md` lines 45 and 104. Cheaper substitute: digits only.
- [x] Compute key rectangles in `engine/layout.c` for any size and DPI. Done when: for each mode 1,000 random sizes plus boundary cases verify full coverage with no overlap and only the scaled 2 px gaps, minimum 40 px keys at 96 DPI per `docs/os-roadmap.md` line 119, and clean refusal without output changes for invalid indices, modes, nonpositive DPI or insufficient space followed by a successful resize. Cheaper substitute: one fixed size.
- [x] Commit: `engine: keypad layout`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-16 | §1 | 56e4c43a44f0ada89284306fd3946872b81b41d6
> **Review:** `docs/reviews/d01-t01-s1.json`

## 2. Display fitting

> **Started:** 2026-12-16T18:57Z

**Corrected 2026-12-16:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-16T18:56:21Z; its review chain is kept as `docs/reviews/01-calculator/D01-T01-s2-chain1.md`.

The number shrinks to fit, groups its digits by the user's own separators and never cuts a digit silently.

**Phase:** 1
**Needs:** none
**Surface:** no

**Threat model:** Native C on Windows and Impossible OS, built and tested from WSL with Python 3. Concurrent callers own distinct buffers. Protect shared allocator counters and limits in `engine/big.c` with C atomics. Test concurrent parse, format and release using SDK threads. Inject allocation failures separately, verifying CALC_MEMORY, no leaks or partial updates and successful retry. No filesystem, device or link access. Treat pasted bytes, locale data, caret offsets, size lists, measured widths and capacity as untrusted, with valid pointers for any declared buffers.

**Corrected 2026-12-16:** The original four separators and paste equality were unspecified. Use comma, point, regular space and narrow no-break space for groups of three, with a distinct point or comma decimal mark, and support no grouping. Carets are UTF-8 byte boundaries, retaining the count of preceding digits. Test insertion and deletion across group boundaries, signs, fractions, partial entry and signed exponents. Reject invalid inputs or insufficient capacity without partial output. Preserve the original result on no fit and report shortening explicitly. Use caller measurements of the complete text at each size, independent of size order. Defaults affect the display API and fixtures only.

Test equality against the visible numeric value, including rounded results from `num_to_text` in `engine/num.h`, never an unseen remainder. For programmer values preserve `prog_format` base, binary nibbles, signedness and width. Exercise maximum-length outputs from all modes, malformed groups, invalid UTF-8, embedded NUL, overflow and recovery. Expose the API in `engine/engine.h`, register `engine/display.c` in `CMakeLists.txt` and invoke independent fixtures in `tests/engine_tests.c`. Native measurement and clipboard integration belong to §3 and §5.

**Corrected 2026-12-16:** Preserve every displayed decimal as a signed decimal coefficient and power of ten on paste, including the 32-digit display of 1 divided by (3 times 10^1210) and both signs at the largest magnitude. Test their exact digits and exponent. Conversion to arithmetic `Num` must be exact or explicitly refuse with CALC_OVERFLOW when a displayed rational exceeds 4096 bits. Never substitute an approximation. Exercise the calculation in `design/SPEC.md` line 60 with minimum two fractional places through grouping and paste, yielding 1,435.20. The windows in §3 and §5 supply that precision and must test scrolling and copying every digit on no fit.

Accept optional sign, decimal digits with optional single decimal mark and at least one digit, optional e/E with signed or unsigned digits. Grouping is optional but must be complete and confined to the integer part. Nondecimal words are unsigned bit patterns in bases 2, 8 and 16, with optional complete binary nibble spacing. Decimal words obey the selected signed or unsigned range. Prove valid and invalid spellings independently, including one past each bound, without wrap or partial writes. Keep both sides of signs, decimal and exponent markers distinct. Collapse either side of an inserted group separator to one raw boundary, skip the separator for deletion and place the caret before the separator on regrouping. Reject mid-scalar offsets. Assert exact edited bytes and offsets. For an unsorted list of positive sizes and measured full widths, test multiple fits, equality, one pixel less, no fit (smallest size with explicit overflow), recovery and rejection of invalid lists and measurements. Prove a compiling mutation fails.

**Corrected 2026-12-16:** Exercise a strict parser with 1 followed by a decimal point, 1233 zeros and 1 (refuse CALC_OVERFLOW without rounding or overwriting the result), then retry with 1.25e-1232 (reduce first and accept the exact value). Atomically reserve allocation capacity before allocating, return it on failure, and test concurrent contenders under one shared limit and reuse after release.

**Build order:**

1. Write `engine/display.c`. Done when: grouping matches the table for four separators.
2. Add fitting. Done when: every result has a size that fits or says it is shortened.

- [x] Group whole digits with caller-given separators in `engine/display.c`. Done when: typing inside a grouped number keeps the caret's digit. Cheaper substitute: commas always.
- [x] In `engine/display.c` choose the largest of a list of sizes that fits a width. Done when: the longest result of each mode fits or is marked. Cheaper substitute: clipping.
- [x] In `engine/display.c` read pasted text back into a number in the user's format. Done when: every shown value pastes back equal. Cheaper substitute: digits and points only.
- [x] Commit: `engine: display fitting`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-16 | §2 | b2bceda2962d7516619dc99697514d0be4a6debc
> **Review:** `docs/reviews/d01-t01-s2.json`

## 3. Standard parity

> **Started:** 2026-12-16T19:21Z

**Corrected 2026-12-16:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-16T19:19:09Z; its review chain is kept as `docs/reviews/01-calculator/D01-T01-s3-chain1.md`.

Build the approved Standard design through native Impossible UI. This section revises the earlier keypad spacing and memory geometry at their source. Keep engine behaviour and shortcut coverage.

**Phase:** 2
**Needs:** none
**Requested-by:** impossible/main 1797459548938768-2fab98
**Parked 2026-12-17:** Integrate the four independently verified deliveries from §§7 to 10. Impossible SDK owns the approved B1 rounded CalculatorBackspace symbol (1797448269313111-8dd579), Windows accessibility bridge (1797449013595087-eab635), shared text metrics (1797449118786867-58710d) and Windows 11 title bar (1797457631408880-1b8d99). Complete native focus loss, accessibility, typography, rounded corners and fixture evidence, then rerun both compact captures on a Windows desktop at 96 DPI. This host returned 480 × 717 at 144 DPI. Offscreen diagnostics still differ. No pixel acceptance or completion review yet.
**Surface:** yes
**Threat model:** Native Windows C through the pinned SDK, portable exact engine, Python 3 under WSL for tests and pixel checks. Each window owns its state on its event thread. Other applications may change or lock the clipboard. Validate untrusted text, pointer and key events, cancellation, scale, theme, sizes and capture inputs. Handle allocation and clipboard failure without losing calculations. Use isolated per-run capture and diff directories, reject links and nonregular inputs, bound PNG dimensions, never overwrite reference files or existing artifacts. A full disk, lock, interruption or failed evidence write invalidates the run. Use exclusive fresh destinations, a completion manifest published last, no reuse of incomplete output and a new directory on retry. Test interrupted and refused writes. No persistent settings in this section.

**Corrected 2026-12-16:** The original tier 1 item covered the window alone. Clipboard text requires tier 2 per the pinned SDK's `include/impossible/clipboard.h` and `abi/tiers.json`. Use the measured tier, leaving engine tests at tier 0. Verify pointer and keyboard results through native readback, including the four reference operations, no-fit scrolling and full-value copy, malformed paste and retry, theme and focus retention, disabled memory, cancellation, repeat, clear and error recovery. Use a test clipboard for automated interaction so live clipboard contents stay untouched. History and mode destinations are owned by §4 and §5. Retain exact pixel acceptance and record discrepancies until resolved.

**Corrected 2026-12-16:** Run production Standard handlers in a native test executable and launch Calculator with an explicit test-only fixture for actual capture. Fail on missing launch, skipped cases, disconnected input or stale evidence. Bind each fresh run to the committed candidate, binary digest, unique run ID, mode, theme, scale and actual PNG digests. Read both compact surfaces back at 96 DPI. Never accept supplied references as captures. Check the §7 reference migration against the reviewed preview and keep native proof separate.

- Prove atomic paste in `engine/standard.c` for signed, exponent and grouped exact operands, including 10 + 1,234.5 = 1,244.5. Paste replaces the active operand, keeps pending binary work, clears repeat history, accepts representable values beyond typed entry length, and refuses overflow or allocation failure without mutation. Test repeated equals, retry, fresh entry, memory and history.
- Exercise the real clipboard adapter against isolated transport doubles for busy, absent, empty, changed, malformed, oversized and failed writes and subsequent retry. Test transient initialization, operation, paste and formatting allocation failures for named errors, intact calculation, cleanup and retry.
- Drive each Standard action through available pointer, touch, keyboard, numpad, modifier and focused activation paths. Check native displayed text, unary operations, CE versus C, repeated equals, MS of zero, MR, M+, M-, MC, memory indication and disabled shortcuts. Commit pointer actions on matching release only. Only Backspace repeats after a hold. Exit, focus loss, capture cancellation or competing contact cancels repeat and release. Verify no duplicate action.
- Verify native move, resize, minimize, maximize, close and keyboard traversal, accessible control names, roles, values, enabled state and focus. At each specified DPI and across scale changes check all key edges, hit ownership, gutters, minimum size, error recovery, hover, press, theme and system contrast. Measure the full result at each size with the same native face and metrics as drawing. Test exact fit, one pixel below, grouped long results, rounded fractions, retained operand scale, end-visible expression, both scroll ends and complete copy.

**Corrected 2026-12-16:** Ctrl+C and Ctrl+V precede keypad dispatch and issue one request per press. Copy is suppressed on calculation errors. Announce success or failure briefly, then restore the expression. MC and Ctrl+L clear stored memory during errors without clearing the error. Tab focus enables Space and either Enter to invoke the focused control once. Otherwise Enter evaluates. Until §4 and §5, History and mode switching are unavailable with an accessible reason and no state change. Exercise these through the production window dispatch. Exercise an ordinary launch separately from the explicit capture fixture. Reject stale candidate and binary identities, mixed run IDs, swapped themes, reference substitution, wrong hashes and incomplete manifests. Verify the §7 reference migration and all four SDK integrations together before final parity.

**Requested-by:** impossible/main 1797448269344226-7a1081
**Fidelity:** `design/SPEC.md` Standard and Pixel acceptance, `design/frames/standard-compact-dark.png` and companion frames.
**Job:** calculate by keys or pointer without a surprise.
**Treatment:** Native Impossible UI with the approved Calculator geometry, palette and typography.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Register the window and native tests in `CMakeLists.txt`, declare the measured tier, revise keypad geometry and wire `src/main.c` and `src/standard.c`. Done when: an ordinary empty-state launch accepts a real event and a recorded click script gives the engine's results on screen.
2. Wire the keyboard and clipboard. Done when: the keyboard walk passes.

3. Verify the assembled Standard window after §§7 to 10. Done when: the client, caption and assembled window pass the Windows 11 window contract in `design/SPEC.md`.

- [ ] Test the Windows 11 window contract in `tools/check_frames.py` per `design/SPEC.md`. Done when: independently referenced client, chrome and assembled captures pass, the old fixed 320 × 478 client assumption is retired, a shifted seam or duplicate caption fails and native resize, focus, caption commands and DPI changes work. Cheaper substitute: checking content only.
- [ ] Draw the keypad and display in `src/standard.c` for light, dark and contrast at 100 to 300 percent. Done when: reference frames match. Cheaper substitute: one theme.
- [ ] Press, hold, cancel and repeat keys by pointer and keyboard. Done when: leaving a pressed key cancels it. Cheaper substitute: acting on press.
- [ ] Copy and paste with the display's format. Done when: a pasted `1,234.5` calculates. Cheaper substitute: copy only.
- [x] Raise the program from tier 0 to tier 2 in `app.json` and `CMakeLists.txt` with window and clipboard calls. Done when: the build's measured tier equals the declared one. The SDK refuses a program that declares more than it uses (2026-12-16).
- [x] Update `engine/layout.c` and its independent fixtures per `design/SPEC.md` Standard. Done when: the 34 px memory band and 4 px grid gaps replace the old sizing, and scaled edges and hit tests agree. Cheaper substitute: stretching uniform rows.
- [ ] Wire theme switching and result copy feedback in `src/standard.c` per `design/SPEC.md`. Done when: both themes retain input, disabled memory and keyboard focus work, and copy failure preserves the value. Cheaper substitute: static chrome.
- [ ] Implement `tools/check_frames.py` per `design/SPEC.md` Pixel acceptance. Done when: both native Standard compact frames match exactly and a single changed pixel, missing image or wrong size fails with diagnostic evidence. Cheaper substitute: visual inspection.
- [ ] Commit: `calculator: the standard window`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --suite standard --actual build/native-frames` with fresh native launch and interaction checks on the candidate captures and require zero mismatches per `design/SPEC.md`.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 4. History and memory

History beside or below the keypad, memory values, reuse of an entry, clear, and both kept between runs.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** `design/SPEC.md` History and memory and Pixel acceptance, `design/frames/standard-history-light.png` and companion frames.
**Job:** calculate by keys or pointer without a surprise.
**Treatment:** Native Impossible UI with the approved Calculator geometry, palette and typography.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Write `src/history.c`. Done when: an entry chosen from history becomes the current value.
2. Keep both in a file in the user's folder. Done when: a restart shows them.

- [ ] List entries with virtual rows in `src/history.c`. Done when: 1,000 entries scroll. Cheaper substitute: 20 rows.
- [ ] Save and load with a version and a checksum. Done when: a damaged file is set aside and the program starts. Cheaper substitute: ignoring errors.
- [ ] Clear one entry and all. Done when: a cleared entry is gone after a restart. Cheaper substitute: hiding it.
- [ ] Wire expression editing, result recall and memory actions in `src/history.c` per `design/SPEC.md` History and memory. Done when: both tabs, empty states, narrow stacking, clearing and restart work without shipping demo data. Cheaper substitute: display-only history.
- [ ] Compare native Standard History and Memory with `tools/check_frames.py` per `design/SPEC.md`. Done when: all four expanded frames have zero pixel differences and the keypad stays fixed. Cheaper substitute: compare one theme.
- [ ] Commit: `calculator: history and memory`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --suite pane --actual build/native-frames` on the candidate captures and require zero mismatches per `design/SPEC.md`.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 5. Other modes

The other modes on the same shell, changed from a mode list, each remembering its own state.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** `design/SPEC.md` Scientific and Pixel acceptance, `design/frames/scientific-compact-dark.png` and companion frames.
**Job:** calculate by keys or pointer without a surprise.
**Treatment:** Native Impossible UI with the approved Calculator geometry, palette and typography.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Write `src/modes.c`. Done when: changing mode keeps each mode's state.
2. Write the three windows. Done when: every engine feature is reachable by pointer and by keyboard.

- [ ] Show angle unit, second functions and brackets in `src/scientific.c`. Done when: the engine's whole function list is reachable. Cheaper substitute: the common ones.
- [ ] Show word size, four bases and bit switches in `src/programmer.c`. Done when: toggling a bit equals the engine's result in all bases. Cheaper substitute: one base.
- [ ] Show every unit category in `src/converter.c`. Done when: typing on either side converts. Cheaper substitute: one direction.
- [ ] Align `engine/layout.c` and `src/scientific.c` with `design/SPEC.md` Scientific. Done when: all seven rows, the spanning bottom keys and DEG/RAD match, with extra actions still accessible. Cheaper substitute: reuse the historical grid.
- [ ] Compare Scientific with `tools/check_frames.py` per `design/SPEC.md`. Done when: all six native frames match exactly, and Programmer and Converter use the shared shell with separate functional checks. Cheaper substitute: claiming parity from a shared shell.
- [ ] Commit: `calculator: the other modes`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --suite scientific --actual build/native-frames` on the candidate captures and require zero mismatches per `design/SPEC.md`.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 6. OS roadmap

The work moved here from the Impossible OS roadmap. Each of its items is built, or left out for a stated reason, so that nothing was lost in the move.

**Phase:** 2
**Needs:** none
**Surface:** no

**Build order:**

1. List every item of `docs/os-roadmap.md` in `docs/os-roadmap-answers.md`. Done when: the counts are equal.
2. Build what is missing. Done when: no item is without an answer.

- [ ] Answer each item with the test that shows it, or the reason it is left out, in `docs/os-roadmap-answers.md`. Done when: `tests/test_roadmap.py` finds an answer for every item and fails on a removed one. Cheaper substitute: a summary.
- [ ] Build the items that are missing and wanted. Done when: each has its own test. Cheaper substitute: noting them.
- [ ] Commit: `calculator: every item of the OS roadmap is answered`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 7. Backspace key

> **Started:** 2026-12-16T22:49Z

**Corrected 2026-12-17:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-16T22:46Z; its review chain is kept as `docs/reviews/01-calculator/D01-T01-s7-chain1.md`.

Adopt CalculatorBackspace U+E94F from the SDK manifest. Approval 1797456561920200-c5ab91 replaces B with B1 Rounded, Regular only, for SDK request 1797448269313111-8dd579. Read the original B1 approval with `git -C ../SDK show 9c223b540154d2752e87ba259b83eb724a3fa3cd:icons/source/approved/CalculatorBackspace.svg` and its `CalculatorBackspace.20.svg` companion. Require SHA-256 `eb3dd23fcc293ce8564092e1de11aa7bcc072a6c183f0fc594d6796671ce4a5d` (16) and `630f124e9a94422d5c9a5c41c3d1bf3fe778b00861aba60705545fe94bfada02` (20) for the pinned approval sources. Reject either missing or changed size.

**Phase:** 2
**Needs:** none
**Parked 2026-12-17:** Impossible SDK D01 T02 §15 owns delivery under 1797448269313111-8dd579. The B1 artwork is on SDK main at `9c223b5`, but the latest successful main build `bd2a8f6` lacks it. Resume when the committed manifest and a green main build both contain CalculatorBackspace. Verify the exact revision again before the separate pin commit. No native or preview migration has shipped.
**Threat model:** Native Windows Standard key and offline preview, pinned SDK artwork, WSL build and Windows interaction tests. Treat pointer and keyboard streams, cancelled holds, scale and theme changes, absent or altered references, SDK revisions and interrupted capture writes as fallible. A locked file, interruption, concurrent edit or full disk must never publish a mixed baseline. Preserve the original preview and twelve frames in Git at `1f3b4c92eb3cf9d99a49eb445a178b9e577ff2cc`. Capture all twelve in fresh scratch, verify dimensions, state identities, SDK glyphs, pixel equality outside the respective key and unchanged destination hashes before publication. Publish through one Git commit after readback. Refuse incomplete sets and dirty destinations. On failure recover only this run's writes from the recorded baseline if still unchanged, retain scratch evidence, protect concurrent work and retry in fresh scratch. No persistent state or private glyph library.
**Corrected 2026-12-17:** SDK source files under `icons/source/approved/` must match B1 exactly. Generated regular artwork can convert quadratic curves to equivalent cubics. Compare rendered geometry, both sizes and Regular style. Exercise the production key in isolation with SDK drawing at 96, 120, 144, 192 and 288 DPI on native canvases, retaining both themes for inspection. Reject an absent, misaligned, wrong-sized or substituted symbol and changes outside the preview key. Test one action on release, repeated deletion on hold, exit and cancellation without extra deletion.
**Corrected 2026-12-17:** Test native rest, hover, focus and press in both themes and system contrast at each scale. Verify centered, unclipped artwork, contrast, focus outline and pressed offset against the SDK glyph and approved key treatment. For mouse and touch on native and preview, assert no deletion before 450 ms, one deletion at each of the first two repeat ticks 75 ms apart, no extra deletion on release or cancellation and no later deletion from stale ticks. Exercise short release, drag out, capture loss, competing contact, focus loss and keyboard input. Preserve the preview accessible name and add a native semantic name independent of paint.
**Corrected 2026-12-17:** In native and browser tests compare calculation state after short and held deletion on completed results, pending operands, decimals, negatives, zero and errors. Backspace on a completed calculation keeps repeat history, so `2 + 3 = Backspace =` ends at 8. Check subsequent equals after each case. The first competing input cancels a pointer hold before changing the operand. Verify physical key repeat stops at key-up, focused Space and either Enter act once, modifiers are refused and stale timers never erase newly typed digits. Exercise pending and repeating holds through focus loss, DPI and theme changes, then release, repaint and reactivate. Verify focus, current hit regions and retained value.

**Surface:** yes
**Fidelity:** `design/SPEC.md` Standard, `design/frames/standard-compact-dark.png` and its light companion with the approved B1 revision.
**Job:** delete one digit or hold to repeat.
**Treatment:** SDK Regular 20 px symbol in the existing function key.
**Chrome:** existing Calculator key, independent of the title bar.

**Build order:**

1. Verify SDK artwork and pin a green build separately if needed. Done when: the symbol resolves from the pin and the app builds.
2. Update the preview and native key. Done when: both use the same approved artwork and the interaction tests pass.

- [ ] Implement recoverable publication of the preview, SPEC and twelve frames in a scratch import script per the threat model above. Done when: isolated tests cover competing edits, locks, full disk, interruption, failed commit and failed recovery, with ownership checked at every replacement, staged content read back, independent edits preserved, fresh retry verified and all approved files published in one verified commit. Cheaper substitute: copying over live references one at a time without recovery.
- [ ] Cancel pending and active holds in `src/standard.c` on real `IM_WINDOW_FOCUS_LOST`, competing input and scale or theme transitions per the interaction contract above. Done when: a Windows test receives at least three real scheduled callbacks, then proves cancellation, notification coexistence, scheduling failure and successful retry without any stale deletion. Cheaper substitute: directly setting deadlines and calling the tick handler.
- [ ] Expose the Backspace name in `src/standard.c` independently of artwork per `design/SPEC.md`. Done when: native semantic readback and both preview modes report Backspace without relying on a painted string. Verify external UI Automation in §9. Cheaper substitute: naming only the SVG.
- [ ] Replace the Iodine outline in `design/calculator.html` and its instructions in `design/SPEC.md` per the B1 approval. Done when: all twelve frames are refreshed from the approved preview with no unrelated changes. Cheaper substitute: native output used as a reference.
- [ ] Implement Backspace pointer and touch repeat in `design/calculator.html` per the interaction contract above. Done when: browser tests in both modes and themes verify intermediate values, cancellation, no trailing click and keyboard activation. Cheaper substitute: click only.
- [ ] Extend `design/check_symbols.py` per the SDK manifest. Done when: the original five checks still pass and a changed Backspace path, size or style fails. Cheaper substitute: checking the symbol name.
- [ ] Draw the pinned symbol in `src/paint.c` per `design/SPEC.md`. Done when: native light and dark key captures match the SDK glyph, the Backspace name remains available and `tests/standard_tests.c` proves release, repeat and cancellation. Cheaper substitute: a text label or private outline.
- [ ] Commit: `calculator: use the approved Backspace symbol`

**Test checkpoint:** `python3 design/check_symbols.py` and `python3 ../SDK/tools/app_build.py .` pass. Prove failed writes and interruption cannot publish partial references and that a clean retry succeeds. Run the calculation, input ownership, browser interaction and native scheduling cases above. A disconnected Windows timer must fail. Record the native key captures at authored size and scaled sizes in all specified states. A missing or substituted glyph fails independently of full-window parity in §3.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 8. Display typography

Adopt SDK D01 T02 §10 for request 1797449118786867-58710d.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** `design/SPEC.md` Standard and Finish, `design/frames/standard-compact-light.png` and dark companion.
**Job:** read and copy the full result at any supported scale.
**Treatment:** approved Lato weights, tabular digits and Liberation Sans Bold equals.
**Chrome:** existing display and keys.

**Build order:**

1. Verify and pin a green SDK revision separately if needed. Done when: the app builds with the shared text features.
2. Measure and draw with identical settings. Done when: display bounds agree with native glyph positions.

- [ ] Use shared tracking, tabular digits and face metrics in `src/paint.c` per `design/SPEC.md`. Done when: the result has -1 px tracking at 96 DPI and equal digit advances without manual glyph shifts. Cheaper substitute: editing layout positions.
- [ ] Exercise native measurement in `tests/standard_tests.c` per §2. Done when: exact fit, one pixel under, scrolling, complete copy, trailing zeros and long expressions work at 100 to 300 percent in both themes. Cheaper substitute: testing only a short result.
- [ ] Commit: `calculator: use SDK display metrics`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` passes. Record native text captures and measured advances. Removing tracking or using the wrong weight must fail.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 9. Screen reader

Adopt SDK D07 T01 §8 for request 1797449013595087-eab635.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** `design/SPEC.md` Standard and Finish, `design/frames/standard-compact-dark.png`.
**Job:** navigate and calculate with a screen reader.
**Treatment:** expose the live controls and result without changing the approved visuals.
**Chrome:** the app subtree of the current SDK host.

**Build order:**

1. Verify and pin a green SDK revision separately if needed. Done when: the Windows bridge is available in the build.
2. Bind the controls and inspect them through a Windows client. Done when: an external client can read and operate Standard.

- [ ] Expose the real Standard controls in `src/standard.c` through SDK UI Automation per D07 T01 §8. Done when: names, roles, values, focus, bounds, disabled reasons and actions follow live state, including Backspace and unavailable destinations. Cheaper substitute: a static tree.
- [ ] Test a Windows client in `tests/test_accessibility.py` per D07 T01 §8. Done when: keyboard and provider activation agree, errors and copy notices announce once, theme changes preserve focus and closed windows have no live elements. Cheaper substitute: inspecting internal peers alone.
- [ ] Commit: `calculator: expose Standard through Windows UI Automation`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` passes with the external client test executed. Disconnecting a peer or duplicating an announcement fails.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## 10. Windows 11 caption

Adopt SDK D05 T01 §27 for request 1797457631408880-1b8d99.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** `design/SPEC.md` Windows 11 window contract, SDK `reference/cases/title_bar.json` and app actions in `design/frames/standard-compact-dark.png`.
**Job:** move and manage the window while retaining theme and memory actions.
**Treatment:** one SDK Windows 11 caption with approved app content.
**Chrome:** SDK host, caption buttons, corners and backdrop.

**Build order:**

1. Verify and pin a green SDK revision separately if needed. Done when: the title bar and reference cases are available.
2. Move header responsibilities into SDK slots. Done when: caption commands and app hit areas are distinct.

- [ ] Adopt the SDK window host in `src/standard.c` and remove preview chrome from `src/paint.c` per `design/SPEC.md`. Done when: every window has one SDK caption, content starts below it and memory and theme actions clear drag and system buttons. Cheaper substitute: painting the preview title inside the client.
- [ ] Verify native caption behaviour in `tests/test_window.py` per the pinned SDK title bar cases. Done when: active and inactive frames, maximize, restore, minimize, close, dragging, system menu, resizing, theme and DPI changes match the SDK, and overlap or duplicate captions fail. Cheaper substitute: checking a static title.
- [ ] Commit: `calculator: host the Windows 11 caption`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` passes with the window tests executed. Compare native caption captures to the pinned SDK cases at their declared scales and preserve evidence for §3.

> **Withdrawn:** 2026-12-17 | Operator, 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". The new design replaces what this section builds; D01 T02 has the work.

## Verification

- A recorded script of every mode passes on Windows.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.
