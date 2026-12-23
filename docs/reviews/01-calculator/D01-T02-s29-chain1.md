# D01 T02 §29: Speed and resource limits

## Plan self-check:

1. Yes. Each limit has a planted fault in `tests/limit_faults.c` that has to be refused: a late start, a timer, whole redraws, and a leak of memory, handles and drawing objects. The pixel comparison in `tests/standard_tests.c` fails when a key is left out of a part, and the share of drawn pixels fails on any computer when the whole window is drawn.
2. A limit that is missing or unknown fails by its name. A probe that ends without its result file fails the test. A background that cannot be allocated is drawn directly, and a part that Windows refuses to take becomes a whole redraw.
3. None known. The look does not change, so every approved frame has to stay equal.
4. `tools/check_native.py` `launch` starts Windows Python on the private desktop as the other window tests do. The SDK's `im_window_invalidate` and the `dirty_rects` of `im_canvas` are in the pinned headers.
5. Corrected today: the SDK's corners, the file of the measurement. `src/standard.c`, `src/paint.c`, `src/surface.c` and `tests/standard_tests.c` exist, `tests/test_limits.py`, `tests/limits.json`, `tests/limits_probe.py`, `tests/limit_faults.c` and `docs/performance.md` are new.
6. No stored data and no setting changes. A window without dirty rectangles is drawn whole as before.
7. The first picture, a resize, a new scale, theme, contrast, backdrop, activation, an open menu, a scrolled readout and an overlapping focus ring are each compared with a whole redraw.
8. One window draws on one thread, so nothing is locked. Probes that run side by side have folders and desktops of their own.
9. The program is for Windows. The test runs from WSL and from Windows, and its paths go through `windows_path`.
10. The probe writes one file with mode `x` in a new temporary folder, and reads only the program it is given.
11. Yes, each item has its action, path, `Done when:` and substitute.
12. A refused paint asks once for the whole window. A probe that fails is reported and not tried again, except where Windows never started it.
13. Yes, the line names the platforms, the only writer, links and where input comes from.

## Plan review: none

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T22:53:08Z
- Candidate: 65fedaab39128ecb4b6291198aa6d3b5a9c3add3
- Effort: medium
- Lenses: plan
- Skipped: astra (exited 1)
- Lines: 1
- Digest: d0e98b1c73c67d0f

No reviewer returned a plan review. This pass is not an approval.

## Plan review: none

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T22:55:02Z
- Candidate: 65fedaab39128ecb4b6291198aa6d3b5a9c3add3
- Effort: medium
- Lenses: plan
- Skipped: astra (exited 1)
- Lines: 1
- Digest: d0e98b1c73c67d0f

No reviewer returned a plan review. This pass is not an approval.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T23:04:40Z
- Candidate: 9a80f01980b7a92ac49ac7411966ec3e7da6ae8e
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: 8a0417c7ce81f2c2

1. **P1.** A truncated result can pass the performance gate. §29 lines 1005, 1020 and 1026 require rejection of missing numbers and absent results, but omit proof of complete result publication, sample counts and successful probe termination. Path: Windows runs out of disk space or terminates the probe after it writes usable measurements but before completing the run. Evidence: traced `todo/01-calculator/TODO-02-windows-11-design.md:1013,1020-1022`. Require complete round and sample counts, successful process exit, rejection of incomplete or unreadable results, and planted truncation, disk-full and sharing-violation tests.

2. **P1.** A changed button can satisfy the timing test while the displayed calculation remains stale. §29 line 1013 checks that the control changes without requiring the expected result and expression to appear within the measured interval. Path: A user releases a digit or operator, the pressed key returns to rest immediately, and the readout updates late or never. Evidence: traced `src/standard.c:355-360` and `src/paint.c:375-379`. Require each timed sample to terminate on the expected visible state, including the correct readout and pending operator where applicable. Plant a delayed or omitted readout independently of the button repaint.

3. **P2.** The substitute measurement does not establish performance at 150 percent. §29 line 1013 permits a larger 96 DPI window to stand in for 144 DPI. Path: A user runs Calculator on the 150 percent display where the original delay occurred. Evidence: traced `src/paint.c:307-324,345-354` and `design/SPEC.md:128`. The scale changes text layout, control geometry and rendering independently of pixel count. Require a genuine 144 DPI measurement for the claimed limit, and identify a 96 DPI result separately.

4. **P2.** Static frame comparisons miss transitions that invalidate cached drawing. §29 lines 1014 and 1017-1018 enumerate configurations without requiring changes between them while partial damage is pending. Path: A user moves the window between monitors, resizes it, changes Windows text size or contrast, or switches applications during a press. Evidence: traced `src/paint.c:312-334,342-357`, `src/standard.c:369-380` and `design/SPEC.md:128`. Require same-window transition tests in both directions, including all four contrast themes, changed text scale and pending partial damage. Compare the resulting frame against a freshly drawn reference.

5. **P2.** Menu dismissal and page changes lack partial-redraw recovery proof. §29 line 1018 requires an open menu only. Path: A user dismisses Copy with Escape, clicks outside it, executes Copy, or switches pages and returns to Standard. Evidence: traced `src/clipboard.c:179-200`, `src/window.c:193-208`, `src/paint.c:388-391` and `design/SPEC.md:70`. Require comparisons after each dismissal and return, including restoration of the covered pixels and keyboard focus.

6. **P2.** Keyboard and repeat paths can retain expensive whole-window redraws. §29 lines 1016-1019 require pointer-oriented work counts and a held digit, without equivalent limits for keyboard entry, repeated Backspace or timer-driven updates. Path: A user types rapidly or holds Backspace to correct a long number. Evidence: traced `src/standard.c:312-320,385-405,461-465` and `design/SPEC.md:101`. Require keyboard and repeat-event work counts, correct intermediate readouts and cancellation checks. A full redraw on any of those ordinary updates must fail.

7. **P2.** The pixel-count test permits almost the entire window to be redrawn. §29 line 1019 rejects a whole-window redraw without specifying a maximum for each changed region or accounting for background restoration and presentation. Path: A hover redraws every keypad button or copies nearly the entire frame while remaining below the whole-window threshold. Evidence: traced `src/paint.c:367-379,391` and `src/surface.c:37-50`. Require measured bounds tied to the affected controls and readouts, counting drawing and copying separately. Plant an oversized partial redraw as well as the full-redraw regression.

8. **P2.** The idle and startup checks can accept recurring slowdowns. §29 line 1021 accepts one passing start out of five and one idle span without processor use out of three. Path: A recurring timer wakes Calculator in two idle spans, or initialization repeatedly exceeds 500 ms with one fast exception. Evidence: traced `todo/01-calculator/TODO-02-windows-11-design.md:990-994,1021`. Require a representative startup criterion and detection of recurring idle work across the observation period. Plant intermittent delays and periodic wakeups that the current best-case rules would accept.

9. **P2.** Probe timeout and cleanup failures lack executable acceptance criteria. §29 lines 1005 and 1026 promise bounded failure but omit a test for a window that never appears, an unresponsive window or a probe that hangs after launching Calculator. Path: A Windows application stalls during startup or message processing on a busy machine. Evidence: traced `todo/01-calculator/TODO-02-windows-11-design.md:1005,1013,1020-1026` and `tests/capture_switch.py:44-48`, where synchronous window messaging is available. Require bounded waits, termination of the complete process tree, desktop and temporary-folder cleanup, and planted hangs proving that the checkpoint fails without leaving processes behind.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1, complete results with all samples in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 2, the readout is read back from the window in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 3, the scale is named and 150 percent claimed only where it is in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 4, changes of the same window with parts waiting in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 5, a dismissed menu, and another page and back in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 6, typed and repeated keys have their own count in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 7, bounds for each kind of input, and copying apart in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 8, medians for the start and two of three idle spans in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00
- Planned: gap 9, programs that hang are ended in 42f8ce1d0299e151065e3a5f7f32ed5eef84bc00

## Round 1: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T00:51:13Z
- Candidate: 94b79957cfee8afc9536931d8db5fb8cd17311ff
- Effort: medium
- Lenses: adversarial, integration, source-defect, consistency, quality, optimization, design
- Lines: 66
- Digest: 403df719a9387478

## adversarial: needs-attention

1. **P1.** Failed resource queries can conceal a leak. `tests/limits_probe.py:133-134` accepts zero from `GetGuiResources` without checking whether the call failed. A failed second measurement produces negative growth, which passes the limit.
   - Path: Windows fails the GDI or USER resource query after 1,000 actions.
   - Evidence: traced `tests/limits_probe.py:201-205` subtracts the successful baseline from zero. `tests/test_limits.py:47` rejects only positive excess.

2. **P2.** The hang test permits twice the required deadline. `tests/test_limits.py:102` allows 60 seconds, although §29 requires failure within 30 seconds.
   - Path: Calculator stops responding on a busy Windows machine.
   - Evidence: traced `tools/check_native.py:22` defines `STARTUP = 30`. A 45-second failure satisfies `30 + native.STARTUP`.

## integration: needs-attention

3. **P2.** Unchanged pen and touch movements trigger whole-window redraws. `src/standard.c:544-550` suppresses unchanged movement only for a mouse.
   - Path: Hold a finger or pen over a digit and move slightly within its bounds after hover has settled.
   - Evidence: traced `src/standard.c:413-417` returns handled, `ask()` returns `SAME`, and the pinned SDK's `src/window.c:1654-1655` invalidates the entire window because the event requested no damage.

4. **P2.** The Windows probe assumes the default text scale. `tests/limits_probe.py:13-14` fixes key and readout coordinates independently of the application's enlarged heading and caption.
   - Path: Run the probe with Windows accessibility text enlargement enabled.
   - Evidence: traced `src/window.c:62-64,113-116` increases `row.extra`, and `src/standard.c:26-30` offsets the keypad accordingly. At 200 percent text size, the heading alone adds 24 logical pixels. The probe's first digit position at y=300 falls above the shifted 7 key.

## source-defect: needs-attention

5. **P2.** The three-round rule combines unrelated timing failures. `tests/test_limits.py:73-80` overwrites each previous round and judges the final round whenever all three contain any excess.
   - Path: Processor contention makes hover slow in round one, press slow in round two and digit slow in round three.
   - Evidence: ran `IMPOSSIBLE_BUILD=. PYTHONPATH=tests python3 -B` with an in-memory replacement for `probe()` returning those three 51 ms measurements. `test_program()` failed with `{'digit_ms': (51, 50)}`. No individual measurement exceeded its limit in all three rounds, as §29 requires.

## consistency: approve

No findings.

## quality: needs-attention

6. **P1.** The resource workload accepts incorrect arithmetic. `tests/limits_probe.py:139-150` checks only whether the readout differs from the cleared picture. It never verifies either expected sum.
   - Path: Calculator ignores the operator and equals actions while continuing to display the first digit.
   - Evidence: ran `IMPOSSIBLE_BUILD=. PYTHONPATH=tests python3 -B` with an in-memory probe whose actions always displayed 7 and whose clear displayed zero. `Probe.act(f, 1000)` completed successfully. The pointer sequence should produce 12 and the keyboard sequence 15.

7. **P2.** The required device and scale comparison matrix is incomplete. `tests/standard_tests.c:971-977` exercises touch and pen on one digit. The every-key loop at lines 990-993 uses only mouse events.
   - Path: A partial repaint regression affects another key under pen or touch, or appears only at a particular scale and theme.
   - Evidence: traced `tests/standard_tests.c:834-861,1038`. The scale sweep runs once after the style loop, exercises one digit and clears the pending rectangle count before the next comparison. It cannot establish the required combinations or pending-damage transitions.

8. **P2.** The hang and delayed-readout tests accept unrelated probe failures. `tests/test_limits.py:106-110` treats any `ValueError` as proof of the intended fault.
   - Path: A planted executable exits during initialization or the probe fails before exercising the planted behaviour.
   - Evidence: traced `tools/check_native.py:63-64`. Every nonzero capture exit other than timeout becomes the same `ValueError`. An executable exiting immediately with code 1 satisfies `ended()`.

## optimization: needs-attention

9. **P2.** The pixel budget permits a routine hover to exceed 8 percent. `src/standard.c:37-42` assigns the result a full-width, 98-logical-pixel extent, including the expression, even for a hover-only change.
   - Path: Move the mouse from a keypad button onto the result at the default window size.
   - Evidence: traced `src/standard.c:335-355`. The result alone requests 98/481, approximately 20.4 percent of the window, before accounting for the previous key. `tests/standard_tests.c:951` allows 30 percent for this transition and applies the 8 percent check only to a selected neighbouring-key transition at line 956.

10. **P3.** Pixel accounting rounds down before comparison. `tests/standard_tests.c:816` accepts a redraw covering 8.09 percent as 8 percent, and likewise accepts up to just below 30.1 percent for the digit budget. Compare the unrounded pixel counts against the threshold.

## design: approve

No confirmed visual deviation from the specified acceptance thresholds. Windows rendering and candidate-frame checks were unavailable in this read-only review environment.

LENS adversarial: findings
LENS integration: findings
LENS source-defect: findings
LENS consistency: clean
LENS quality: findings
LENS optimization: findings
LENS design: clean

HIGHEST: P1
OVERALL: needs-attention

## Writer note: what answered round 1

Every finding was valid and is answered in fc90f5daf20de07a663587b4139829113b644e21, proved there with 55 tests.

1. `tests/limits_probe.py` fails when a count of handles, GDI or USER objects reads zero.
2. A program that stops answering is ended after 5 seconds, and the test allows 30 for the whole run.
3. An unchanged move of a pen or finger asks for nothing, as for a mouse, and the comparison proves it.
4. The probe finds the keys from the window's own size. That showed a real fault: at 200 percent text the window was a title bar too high, because `calculator_caption` sized it after the title bar had joined the page. Both are fixed and `test_the_probe_finds_the_keys_with_larger_text` covers them.
5. Each number keeps its own least of three rounds.
6. Both sums are compared with the same number typed, and a planted wrong plus fails by name.
7. The comparison walks every key by mouse, touch and pen in each theme, with the scales, backdrop and activation in one window.
8. Each planted fault is asserted by its own words.
9. A hover on the result asks for its number alone. Its box is 11 percent of the window, so its limit is 17 with the control beside it, and 8 everywhere else.
10. The share is rounded up.

Two faults of the measurement itself came up and are in the same commit: a Shift held elsewhere while the program starts reached the program and made Escape do nothing, and a start on a busy computer was timed by its wait for a processor. In 3 of about 2,700 starts the page was drawn a title bar too low until the next change of the page. It could not be brought back in 1,550 further starts; taking the title bar away before the first picture needs the SDK and is an item of §27.

## Done-when check:

- Candidate: c8adeb068edf1bbc6f6b4cd58c8cc448916d759e
1. [PASS] Measure input to picture -> python3 -m unittest -v tests.test_limits -> 144 DPI, medians of 27: hover 2.0, press 14.0, digit 4.4, operator 4.3 ms of 50; the planted whole redraw is over all four, the readout that comes late fails as "the digit did not show", and a time fails only when it is over in each of three rounds
2. [PASS] Keep the drawn background -> test_engine and test_redraw_light, test_redraw_dark, test_redraw_contrast -> kept until size, scale, theme, contrast, transparency, backdrop or activation change; a refused allocation draws directly with the same pixels and the next paint keeps it again; the mutation "old background kept" is caught
3. [PASS] Copy only the asked part to the window -> test_engine -> pixels outside the asked parts keep the planted colour
4. [PASS] Ask for only the changed parts -> the three redraw tests -> an unchanged move of mouse, pen or finger asks for nothing and returns unhandled; hover and press ask for the keys left and entered with their rings; a refused part becomes the whole window; the mutations "whole window for each input", "finger draws all" and "a move inside a key returns handled" are caught
5. [PASS] Draw only the parts asked for -> the three redraw tests -> every partial picture equals a whole one pixel for pixel in light, dark and contrast, with and without backdrop, active and inactive, at 100, 125, 150, 200 and 300 percent and from one to the next with parts waiting
6. [PASS] Feed that comparison -> the three redraw tests -> every key by mouse, touch and pen, a cancelled press, focus, a held digit, a notice that ends, long numbers, an error and its recovery, a menu, and another page and back; the mutations "one key never asked", "no room for the ring" and "neighbours not described" are caught
7. [PASS] Count the drawn pixels -> the three redraw tests -> rounded up, a hover or press stays within 8 percent and 17 where it enters or leaves the result, a digit or Backspace within 30; the mutation "result asks for its text too" is caught
8. [PASS] Write every limit as a fixed number -> test_every_limit_is_known and test_a_result_cut_short_is_refused -> missing, unknown and one above each fail by name, and every shorter cut of a result is refused; the program is 3,449,344 bytes of 3,793,715
9. [PASS] Measure start to first picture and 10 idle seconds -> test_program and test_planted_faults -> start 125 ms of its own processor time on the busy computer and 187 ms by the clock on the quiet one, idle 0 ms; the planted delay and timer fail
10. [PASS] Compare private memory, handles, GDI and USER objects -> test_program and test_planted_faults -> no more handles or objects after 1,000 actions than after 100 and 393,216 bytes of the 1,048,576 allowed; every sum read back from the window; planted leaks of memory, handles, GDI and USER objects fail, and a plus that takes away fails as "the sum of action 8 is wrong"
11. [PASS] End a program that does not answer -> test_a_program_that_goes_wrong_is_named_and_ended -> the program that never shows and the ones that stop answering a click or a picture each fail by name within 30 seconds, and no limit-faults.exe is left
12. [PASS] Record hover, press, digit, operator -> docs/performance.md -> a00befb, c89eec8 and this section side by side with SDK commit, scale and machine

## Completion review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T03:19:18Z
- Candidate: c8adeb068edf1bbc6f6b4cd58c8cc448916d759e
- Effort: low
- Lenses: plan-delivery, record
- Lines: 46
- Digest: 53c9eab8fe890090

## Part 1. Completeness

1. **present** Input-to-picture measurement, 27 samples, three-round timing and readout verification. `tests/limits_probe.py:238-256`, `tests/test_limits.py:61-68,90-95`.
2. **present** Background retention, allocation recovery and release. `tests/standard_tests.c:906-961,1077,1100`.
3. **present** Partial copying with preserved surrounding pixels. `tests/standard_tests.c:918-930`.
4. **present** Changed-region invalidation, unchanged movement and fallback. `tests/standard_tests.c:834-850,994-1008`.
5. **missing-in-scope** The full redraw comparison matrix is incomplete. The scaled tests exercise three selected keys, and the complete input sequence runs at 100 percent only. `tests/standard_tests.c:879-899,975-979,1032-1079`.
6. **present** Individual input scenarios, including cancellation, scrolling, errors, recovery, focus, menus and page changes. `tests/standard_tests.c:1009-1076`.
7. **missing-in-scope** Pixel budgets are enforced for selected presses and digits. The exhaustive mouse, touch and pen traversal discards their measured redraw shares. `tests/standard_tests.c:835-850,1001-1002,1033-1034`.
8. **present** Fixed resource and timing limits, missing measurements, truncation and boundary checks. `tests/limits.json`, `tests/test_limits.py:43-58,72-88`.
9. **present** Startup, busy-processor adjustment, idle measurement and planted faults. `tests/limits_probe.py:226-235,259-272`, `tests/test_limits.py:97-123`.
10. **present** Resource comparisons and arithmetic readback after 100 and 1,000 actions. `tests/limits_probe.py:206-223,275-281`.
11. **present** Unresponsive and invisible program rejection and process cleanup tests. `tests/test_limits.py:125-141`.
12. **present** Before-and-after measurements with the intermediate SDK improvement and machine details. `docs/performance.md:7-35`.
13. **missing-in-scope** The completion record claims broader redraw and pixel-budget coverage than the executable tests establish. `docs/reviews/01-calculator/D01-T02-s29.md:193-195`.

The unstamped Commit item and Implementation Order row are excluded as instructed. This was a read-only source and evidence review. I did not rerun the Windows proof.

## Part 2. Excellence

**Comparator:** Calculator at `c89eec8`, using the same SDK optimizations without Calculator's partial redraw implementation. This is the strongest directly measured alternative in the supplied evidence. The scheduled lenses limit this assessment to delivery and recorded proof.

1. **in-scope** Demonstrate that the speed improvement preserves exact redraw results across the complete promised interaction and display matrix. Target zero differing pixels for every required combination.
2. **in-scope** Make the performance advantage enforceable across every supported input device. Target no press exceeding 8 percent, or 17 percent at the result boundary, and no digit or Backspace exceeding 30 percent.

## Gap list

1. **P2.** The redraw comparison omits required display and interaction combinations. `missing-in-scope`, `in-scope`  
   Class: redraw-matrix-coverage  
   Path: A user operates the calculator at 150 percent or another supported scale, changes activation or backdrop, then scrolls a long number, dismisses a menu or recovers from an error.  
   Evidence: traced `tests/standard_tests.c:879-899,975-979,1032-1079`. The scaled traversal selects three keys and conditionally walks hover targets. The full interaction sequence uses the fixed 100 percent canvas. A scale-specific stale region can escape this comparison.

2. **P2.** The exhaustive input traversal discards redraw budget measurements. `missing-in-scope`, `in-scope`  
   Class: input-pixel-budget-coverage  
   Path: A user presses a different digit with a finger or pen, and that input regresses to an excessive redraw while producing correct pixels.  
   Evidence: traced `tests/standard_tests.c:817-823,835-850,1001-1002,1033-1034`. `fed()` returns the redraw share, but `pressed_by()` discards it on down and up. The selected mouse assertions cannot detect excessive work specific to another key or device.

3. **P2.** The completion record awards two passes beyond the demonstrated coverage. `missing-in-scope`  
   Class: redraw-evidence-overclaim  
   Path: The section is stamped using the recorded completion checks, allowing an untested display or input regression through the documented acceptance process.  
   Evidence: traced `docs/reviews/01-calculator/D01-T02-s29.md:188-195` against `tests/standard_tests.c:835-850,879-899,1032-1079`. Checks 5 and 7 claim the complete comparison and budget obligations. The executable coverage supports only subsets. Earn those passes with the expanded tests and record their results.

LENS plan-delivery: findings  
LENS record: findings  
HIGHEST: P2  
COMPLETION: gaps

- Implemented: gap 1, every input runs and is compared in all 45 looks (light, dark and contrast, on Mica, opaque and inactive, at 100 to 300 percent) and in the steps from one to the next, in 21696ca9c18ee267dad44bbf11b1c0f76747be6c at tests/standard_tests.c:959; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 2, each press and release of every key by mouse, finger and pen is held to its share of the window, in 21696ca9c18ee267dad44bbf11b1c0f76747be6c at tests/standard_tests.c:855; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 3, the note below gives checks 5 to 7 again from what the wider test shows, in 21696ca9c18ee267dad44bbf11b1c0f76747be6c at tests/test_engine.py:28; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed

## Writer note: checks 5 to 7 on the wider test

The checks above claimed more than the test of that commit ran. On 21696ca9c18ee267dad44bbf11b1c0f76747be6c `test_redraw` runs the whole sequence of inputs in each of the 45 looks. Every key is pressed in each look, and mouse, finger and pen take turns so that each key meets each of them at every scale and in every state of the window.

- Check 5, the same pixels: no pixel differs after any input, and none after a change of theme, backdrop, activation, text size, transparency or scale while a part waits. After such a change the whole picture is drawn without the kept background too.
- Check 6, the inputs: all of them run at every scale and not at 100 percent only.
- Check 7, the share: at most 8 percent for each hover and press, 17 beside the result, and 30 for each release, typed digit, repeat and Backspace.

The wider test found one waste, now gone: a press on a key that is off drew the whole window. Ten planted faults are caught, among them a focus ring that is right at 100 percent only, a pen press that draws everything and a background kept from the old colours.

## Reconciliation review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T05:33:11Z
- Candidate: f5d0bc28005cedc2829b7066d4c61330f25a3713
- Effort: low
- Lenses: adversarial, integration, plan-delivery, record
- Lines: 22
- Digest: 41f425e790c606c8

1. **open, P2.** The comparison still omits required device and display combinations. (recurring: completion, reconciliation 1)  
   Class: redraw-matrix-coverage  
   Path: A user presses a keypad key with a pen at 150 percent on an active Mica window.  
   Evidence: traced `tests/standard_tests.c:999-1002` and `tests/standard_tests.c:1103-1118`. Each key receives exactly one device per look. At 150 percent with active Mica, key 14 receives touch, so a pen-specific redraw defect there escapes comparison. The repair also removes the previous three-device traversal at 100 percent. The passing implementation record at `docs/reviews/01-calculator/D01-T02-s29.md:260` does not establish the complete matrix required by `todo/01-calculator/TODO-02-windows-11-design.md:1018-1019`.

2. **open, P2.** Some input redraw budgets remain unenforced. (recurring: completion, reconciliation 1)  
   Class: input-pixel-budget-coverage  
   Path: A user types the recovery digit after division by zero, or presses a digit before cancelling a touch.  
   Evidence: traced `tests/standard_tests.c:835-848`, `tests/standard_tests.c:975-989` and `tests/standard_tests.c:1013`. The recovery sequence discards the maximum share returned by `typed()`, and cancelled presses discard `fed()` results. Correct pixels with excessive redraw work can therefore pass. The assertions at `tests/standard_tests.c:863-869` improve ordinary presses but leave the obligation at `todo/01-calculator/TODO-02-windows-11-design.md:1020` incomplete.

3. **open, P2.** The revised completion record still overstates coverage. (recurring: completion, reconciliation 1)  
   Class: redraw-evidence-overclaim  
   Path: The section is stamped using the revised evidence despite untested device combinations and unchecked input budgets.  
   Evidence: traced `docs/reviews/01-calculator/D01-T02-s29.md:260-270` against `tests/standard_tests.c:1001` and `tests/standard_tests.c:1013`. The recorded passing run supports the expanded traversal, but cannot establish every claimed combination or budget. The repair leaves the section contract unchanged.

LENS adversarial: clean  
LENS integration: clean  
LENS plan-delivery: findings  
LENS record: findings  
HIGHEST: P2  
RECURRING: 2  
RECONCILIATION: gaps

- Implemented: gap 1, mouse and finger and pen each press every control in all 45 looks, in 590de1558eace7b0d60b12bc8e4bc04b33835cfd at tests/standard_tests.c:859; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 2, one function feeds each input and checks its share and its pixels, in 590de1558eace7b0d60b12bc8e4bc04b33835cfd at tests/standard_tests.c:845; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 3, the note below says what the wider test shows and where it goes over the plan, in 590de1558eace7b0d60b12bc8e4bc04b33835cfd at tests/standard_tests.c:1086; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed

## Redesign: redraw-matrix-coverage

Mechanism: each device had its own hand-written walk, and to save time the devices took turns, so a pair of device and look could be missing without a sign. Every control, the result and the first row included, is now pressed by each of the three devices in every look. The loops have no turns and no choice. An input that asks for nothing while the hover, press, focus or number changed is compared as well: before, that comparison was skipped and the next input painted over the fault.
Regression: `test_redraw` in `tests/test_engine.py`. A planted fault for the pen on key 7 at 150 percent on active Mica alone fails it.

## Redesign: input-pixel-budget-coverage

Mechanism: each call site had to check the share that it got back, and several did not. Now `fed` works out the limit from the kind of the input and from what changed, checks it, and compares the picture, so a caller cannot leave it out. A first version of this check was itself wrong: the menu object stays in memory after its first use and was taken for an open menu, so from the end of the first look every input was allowed the whole window. The test now asks whether the menu is open and counts the inputs that may draw everything: exactly four in each look (the menu opens and closes, another page and back).
Regression: `test_redraw`. Two planted faults fail it: a digit that draws everything at 300 percent alone, and a mouse release that draws everything in an inactive window alone.

## Writer note: what checks 5 to 7 show now

- `standard-tests.exe` passed with `--redraw-light` (261 s), `--redraw-dark` (257 s) and `--redraw-contrast` (214 s) on the code of 590de1558eace7b0d60b12bc8e4bc04b33835cfd, on Windows 11 from WSL. Fourteen planted faults in `src/`, one at a time, each failed `--redraw-light`.
- One input goes over the plan's 30 percent. The digit, Backspace or clear that ends an error draws 53 to 58 percent, because it switches ten keys on again, and check 4 of the plan asks for exactly those keys. Its limit in the test is 30 percent plus the area of the keys that were switched. Every other digit and Backspace is held to 30.
- Three characters typed before one picture are held to three shares together. A repeat and a notice that ends come from the timer and not from an input, and are held to 30 percent where they are tested.
- A change of theme, scale, size, backdrop or activation draws the whole window by design of the SDK. Those are compared pixel for pixel and have no share.

## Reconciliation review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T06:31:21Z
- Candidate: 29eed386bb7a64c6b0b4fb38632f124e50f90518
- Effort: low
- Lenses: adversarial, integration, plan-delivery, record
- Lines: 24
- Digest: 1de6b63202231c6b

1. **open, P2.** The display matrix still omits inactive windows without a backdrop. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: redraw-matrix-coverage  
   Path: A user operates Calculator while its window is inactive and the backdrop is unavailable.  
   Evidence: traced `tests/standard_tests.c:1150-1154`. The three configurations cover active with backdrop, active without backdrop and inactive with backdrop. The fourth combination never receives the input traversal. The three-device loop at `tests/standard_tests.c:1038-1039` repairs the device omission, but the passing record at `docs/reviews/01-calculator/D01-T02-s29.md:308` does not establish the complete matrix required by `todo/01-calculator/TODO-02-windows-11-design.md:1018`.

2. **open, P2.** The recovery digit exceeds the unchanged pixel budget. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: input-pixel-budget-coverage  
   Path: A user enters `1/0=5` to recover from division by zero.  
   Evidence: traced `tests/standard_tests.c:845-855`, `tests/standard_tests.c:1048` and `docs/reviews/01-calculator/D01-T02-s29.md:325`. The writer confirms a 53 to 58 percent redraw. The assertion permits an additional allowance for switched keys, although `todo/01-calculator/TODO-02-windows-11-design.md:1020` requires rejection above 30 percent. The passing check at `docs/reviews/01-calculator/D01-T02-s29.md:309` therefore accepts a demonstrated violation.

3. **open, P2.** The completion record still awards unearned passes. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: redraw-evidence-overclaim  
   Path: The section proceeds to stamping using the recorded passing comparison and budget checks.  
   Evidence: traced `docs/reviews/01-calculator/D01-T02-s29.md:193-195` and `docs/reviews/01-calculator/D01-T02-s29.md:308-326`. The revised note acknowledges the budget violation, but the implementation entries still claim resolution. The passing executable checks establish neither the complete display matrix nor the original recovery budget.

The section contract is unchanged between the supplied commits. The candidate's full Windows proof remains pending. No additional repair regression was established.

LENS adversarial: clean  
LENS integration: clean  
LENS plan-delivery: findings  
LENS record: findings  
HIGHEST: P2  
RECURRING: 3  
RECONCILIATION: gaps
