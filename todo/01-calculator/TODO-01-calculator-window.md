---
schema_version: 1
id: calculator-window
domain: 01-calculator
status: active
title: "TODO-01 -- Calculator Window"
---

# TODO-01 -- Calculator Window

> **Goal:** The finished engine gets its window, on Windows first.

> **Current state:** Measured 2026-11-23. `engine/` holds exact arithmetic, standard, scientific and programmer modes, history and units, with 104,756 checks after two reviews. `src/main.c` only starts it.

## Inputs

- `engine/engine.h`: what the window drives.
- [Approved Calculator design](../../design/SPEC.md), interactive preview and native pixel targets.
- Impossible SDK `docs/specs/2026-11-23-interface-and-apps-design.md`.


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
| 3 | §3 | Standard window with Windows 11 chrome | §1, §2 | [ ] |
| 4 | §4 | History and memory pane pixel parity | §3 | [ ] |
| 5 | §5 | Scientific, programmer and converter | §3, §4 | [ ] |
| 6 | §6 | Every item of the OS roadmap | §5 | [ ] |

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

## 3. Standard window with Windows 11 chrome

> **Started:** 2026-12-16T19:21Z

**Corrected 2026-12-16:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-16T19:19:09Z; its review chain is kept as `docs/reviews/01-calculator/D01-T01-s3-chain1.md`.

Build the approved Standard design through native Impossible UI. This section revises the earlier keypad spacing and memory geometry at their source. Keep engine behaviour and shortcut coverage.

**Phase:** 2
**Needs:** windows-host, display-session, sdk-backspace
**Parked 2026-12-16:** Impossible SDK owns the approved rounded CalculatorBackspace symbol (1797448269313111-8dd579), Windows accessibility bridge (1797449013595087-eab635) and shared text metrics (1797449118786867-58710d). On symbol delivery verify green SDK CI before pinning. Complete native focus loss, accessibility, typography, rounded corners and fixture evidence, then rerun both compact captures on a Windows desktop at 96 DPI. This host returned 480 × 717 at 144 DPI. Offscreen diagnostics still differ. No pixel acceptance or completion review yet.
**Surface:** yes
**Threat model:** Native Windows C through the pinned SDK, portable exact engine, Python 3 under WSL for tests and pixel checks. Each window owns its state on its event thread. Other applications may change or lock the clipboard. Validate untrusted text, pointer and key events, cancellation, scale, theme, sizes and capture inputs. Handle allocation and clipboard failure without losing calculations. Use isolated per-run capture and diff directories, reject links and nonregular inputs, bound PNG dimensions, never overwrite reference files or existing artifacts. A full disk, lock, interruption or failed evidence write invalidates the run. Use exclusive fresh destinations, a completion manifest published last, no reuse of incomplete output and a new directory on retry. Test interrupted and refused writes. No persistent settings in this section.

**Corrected 2026-12-16:** The original tier 1 item covered the window alone. Clipboard text requires tier 2 per the pinned SDK's `include/impossible/clipboard.h` and `abi/tiers.json`. Use the measured tier, leaving engine tests at tier 0. Verify pointer and keyboard results through native readback, including the four reference operations, no-fit scrolling and full-value copy, malformed paste and retry, theme and focus retention, disabled memory, cancellation, repeat, clear and error recovery. Use a test clipboard for automated interaction so live clipboard contents stay untouched. History and mode destinations are owned by §4 and §5. Retain exact pixel acceptance and record discrepancies until resolved.

**Corrected 2026-12-16:** Run production Standard handlers in a native test executable and launch Calculator with an explicit test-only fixture for actual capture. Fail on missing launch, skipped cases, disconnected input or stale evidence. Bind each fresh run to the committed candidate, binary digest, unique run ID, mode, theme, scale and actual PNG digests. Read both compact surfaces back at 96 DPI. Never accept supplied references as captures. Use the SDK symbol request below as a separate approved reference migration, regenerating the twelve frames only from the reviewed preview, extending the symbol checker and keeping native proof separate.

- Prove atomic paste in `engine/standard.c` for signed, exponent and grouped exact operands, including 10 + 1,234.5 = 1,244.5. Paste replaces the active operand, keeps pending binary work, clears repeat history, accepts representable values beyond typed entry length, and refuses overflow or allocation failure without mutation. Test repeated equals, retry, fresh entry, memory and history.
- Exercise the real clipboard adapter against isolated transport doubles for busy, absent, empty, changed, malformed, oversized and failed writes and subsequent retry. Test transient initialization, operation, paste and formatting allocation failures for named errors, intact calculation, cleanup and retry.
- Drive each Standard action through available pointer, touch, keyboard, numpad, modifier and focused activation paths. Check native displayed text, unary operations, CE versus C, repeated equals, MS of zero, MR, M+, M-, MC, memory indication and disabled shortcuts. Commit pointer actions on matching release only. Only Backspace repeats after a hold. Exit, focus loss, capture cancellation or competing contact cancels repeat and release. Verify no duplicate action.
- Verify native move, resize, minimize, maximize, close and keyboard traversal, accessible control names, roles, values, enabled state and focus. At each specified DPI and across scale changes check all key edges, hit ownership, gutters, minimum size, error recovery, hover, press, theme and system contrast. Measure the full result at each size with the same native face and metrics as drawing. Test exact fit, one pixel below, grouped long results, rounded fractions, retained operand scale, end-visible expression, both scroll ends and complete copy.

**Corrected 2026-12-16:** Ctrl+C and Ctrl+V precede keypad dispatch and issue one request per press. Copy is suppressed on calculation errors. Announce success or failure briefly, then restore the expression. MC and Ctrl+L clear stored memory during errors without clearing the error. Tab focus enables Space and either Enter to invoke the focused control once. Otherwise Enter evaluates. Until §4 and §5, History and mode switching are unavailable with an accessible reason and no state change. Exercise these through the production window dispatch. Exercise an ordinary launch separately from the explicit capture fixture. Reject stale candidate and binary identities, mixed run IDs, swapped themes, reference substitution, wrong hashes and incomplete manifests. No approved SDK revision for CalculatorBackspace exists yet. Finish independent work and keep final parity pending the reviewed SDK revision and approved reference migration.

**Requested-by:** impossible/main 1797448269344226-7a1081
**Fidelity:** `design/SPEC.md` Standard and Pixel acceptance, `design/frames/standard-compact-dark.png` and companion frames.
**Job:** calculate by keys or pointer without a surprise.
**Treatment:** Native Impossible UI with the approved Calculator geometry, palette and typography.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Register the window and native tests in `CMakeLists.txt`, declare the measured tier, revise keypad geometry and wire `src/main.c` and `src/standard.c`. Done when: an ordinary empty-state launch accepts a real event and a recorded click script gives the engine's results on screen.
2. Wire the keyboard and clipboard. Done when: the keyboard walk passes.

3. Integrate the delivered SDK title bar. Done when: the client, caption and assembled window pass the Windows 11 window contract in `design/SPEC.md`.

- [ ] Adopt the verified SDK D05 T01 §27 delivery in `sdk.json` and the window host per `design/SPEC.md`. Done when: one SDK caption owns every window, the approved app controls retain their design and the theme actions clear drag and system buttons at every tested DPI. Cheaper substitute: a preview title drawn inside the client.
- [ ] Test the Windows 11 window contract in `tools/check_frames.py` per `design/SPEC.md`. Done when: independently referenced client, chrome and assembled captures pass, the old fixed 320 × 478 client assumption is retired, a shifted seam or duplicate caption fails and native resize, focus, caption commands and DPI changes work. Cheaper substitute: checking content only.
- [ ] Draw the keypad and display in `src/standard.c` for light, dark and contrast at 100 to 300 percent. Done when: reference frames match. Cheaper substitute: one theme.
- [ ] Press, hold, cancel and repeat keys by pointer and keyboard. Done when: leaving a pressed key cancels it. Cheaper substitute: acting on press.
- [ ] Copy and paste with the display's format. Done when: a pasted `1,234.5` calculates. Cheaper substitute: copy only.
- [x] Raise the program from tier 0 to tier 2 in `app.json` and `CMakeLists.txt` with window and clipboard calls. Done when: the build's measured tier equals the declared one. The SDK refuses a program that declares more than it uses (2026-12-16).
- [x] Update `engine/layout.c` and its independent fixtures per `design/SPEC.md` Standard. Done when: the 34 px memory band and 4 px grid gaps replace the old sizing, and scaled edges and hit tests agree. Cheaper substitute: stretching uniform rows.
- [ ] Wire theme switching and result copy feedback in `src/standard.c` per `design/SPEC.md`. Done when: both themes retain input, disabled memory and keyboard focus work, and copy failure preserves the value. Cheaper substitute: static chrome.
- [ ] Implement `tools/check_frames.py` per `design/SPEC.md` Pixel acceptance. Done when: both native Standard compact frames match exactly and a single changed pixel, missing image or wrong size fails with diagnostic evidence. Cheaper substitute: visual inspection.
- [ ] Use the pinned SDK CalculatorBackspace symbol through Impossible UI in `src/standard.c` per impossible/main request `1797448269313111-8dd579` to impossible/apps (U+E94F). Continue other work with Iodine confined to the preview until the approved symbol ships. Done when: `sdk.json` pins the symbol, the native key draws it, the Iodine path is removed from `design/calculator.html` and `design/SPEC.md`, and refreshed frames and artwork checks match the approved SDK shape even if it differs. Cheaper substitute: a shipped stand-in.
- [ ] Commit: `calculator: the standard window`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --suite standard --actual build/native-frames` with fresh native launch and interaction checks on the candidate captures and require zero mismatches per `design/SPEC.md`.

## 4. History and memory pane pixel parity

History beside or below the keypad, memory values, reuse of an entry, clear, and both kept between runs.

**Phase:** 2
**Needs:** windows-host, display-session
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

## 5. Scientific, programmer and converter

The other modes on the same shell, changed from a mode list, each remembering its own state.

**Phase:** 2
**Needs:** windows-host, display-session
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

## 6. Every item of the OS roadmap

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

## Verification

- A recorded script of every mode passes on Windows.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.
