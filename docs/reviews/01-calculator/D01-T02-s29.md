# D01 T02 §29: Speed and resource limits

Planned again on 2026-12-23. The first chain is in [D01-T02-s29-chain1.md](D01-T02-s29-chain1.md): its plan review, round, completion review and two reconciliations, with every answer.

## Plan self-check:

1. Yes. Each limit has a planted fault in `tests/limit_faults.c` that has to be refused: a late start, a timer, whole redraws, and a leak of memory, handles and drawing objects. The pixel comparison in `tests/standard_tests.c` fails when a key is left out of a part, and the share of drawn pixels fails on any computer when the whole window is drawn.
2. A limit that is missing or unknown fails by its name. A probe that ends without its result file fails the test. A background that cannot be allocated is drawn directly, and a part that Windows refuses to take becomes a whole redraw.
3. That contradiction was the one known, and it is corrected. The 50 ms limits are untouched. The look does not change, so every approved frame has to stay equal.
4. `tools/check_native.py` `launch` starts Windows Python on the private desktop as the other window tests do. The SDK's `im_window_invalidate` and the `dirty_rects` of `im_canvas` are in the pinned headers.
5. Corrected today: the share of the window that a digit may draw. One item asked for every key that a digit enables, another refused more than 30 percent for every digit, and after an error ten keys come back, so both could not hold. Every file that the items name exists now.
6. No stored data and no setting changes. A window without dirty rectangles is drawn whole as before.
7. The first picture, a resize, a new scale, theme, contrast, backdrop, activation, an open menu, a scrolled readout and an overlapping focus ring are each compared with a whole redraw.
8. One window draws on one thread, so nothing is locked. Probes that run side by side have folders and desktops of their own.
9. The program is for Windows. The test runs from WSL and from Windows, and its paths go through `windows_path`.
10. The probe writes one file with mode `x` in a new temporary folder, and reads only the program it is given.
11. Yes, each item has its action, path, `Done when:` and substitute.
12. A refused paint asks once for the whole window. A probe that fails is reported and not tried again, except where Windows never started it.
13. Yes, the line names the platforms, the only writer, links and where input comes from.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T06:39:08Z
- Candidate: 9ff1f9f1f79fdd51bc0696f6f22bde17a63f5f50
- Effort: medium
- Lenses: plan
- Lines: 16
- Digest: 44a872f22c8cc7ff

1. **P2.** The pixel budget measures invalidation requests instead of drawing work. §29 lines 1018, 1022 and 1030. Path: A hover redraws the entire backing surface but copies only the requested key to the window. Evidence: traced `tests/standard_tests.c:795-805,819`. The counter sums requested rectangles before the painter runs. Require measurement of actual rendering work and a planted full-surface redraw that preserves partial invalidation and copying but fails the budget.

2. **P2.** Input timing can miss a delayed natural repaint. §29 lines 1012 and 1016. Path: On a busy computer, Calculator handles a click promptly but its queued paint waits behind other work. Evidence: traced `tests/limits_probe.py:154-155,167-183`. The probe sends synchronous messages and forces `UpdateWindow` before stopping its clock. Require a measurement of normal paint delivery without forcing the timed repaint, with a planted delay between invalidation and presentation.

3. **P2.** Operator feedback can pass with the wrong picture. §29 line 1016. Path: A user clicks plus and the expression changes immediately while the waiting operator ring appears late or remains absent. Evidence: traced `design/SPEC.md:99`, `tests/limits_probe.py:173-183,252-254`. The operator sample checks only whether the readout changed. Require the expected operator and selected-key ring to be visible within the measured interval, with a planted missing or delayed ring.

4. **P2.** The startup check can accept an unfinished window. §29 line 1024. Path: Calculator paints a gradient or other nonuniform background before drawing the keypad. Evidence: traced `tests/limits_probe.py:89-96`. Two different pixel values along a scanline satisfy the existing first-picture check. Require recognizable key geometry or ink and a planted background-only first frame whose keypad arrives after the deadline.

5. **P2.** The checkpoint does not prove refusal of disk-full and sharing failures. §29 lines 1008, 1023 and 1030. Path: Windows runs out of space while closing the result file, or another process holds it open during readback or cleanup. Evidence: traced `tests/limits_probe.py:287-298`, `tests/test_limits.py:28-40,80-88`. The existing refusal test exercises truncated JSON in memory. Require write, close, read and cleanup failure tests that demonstrate a failed run even when complete JSON exists, followed by cleanup once the lock is released.

6. **P2.** An ordinary resize with pending damage lacks an explicit comparison test. §29 lines 1008 and 1020-1021. Path: A user enlarges or shrinks the window at unchanged DPI while a key or readout repaint is pending. Evidence: traced `tests/standard_tests.c:1137-1157`. The comparison constructs canvases at fixed logical dimensions across scale changes. Require same-DPI growth and shrinkage with pending damage, checking newly exposed pixels, moved controls and subsequent partial paints against an independent full redraw.

LENS plan: findings  
HIGHEST: P2  
PLAN: gaps  
OVERALL: needs-attention

- Planned: gap 1, the share counts what the surface draws and not what was asked for in 59e2602fef3e4dccc67b141775b0851c72a8ab0e
- Planned: gap 2, Windows delivers the timed picture by itself in 59e2602fef3e4dccc67b141775b0851c72a8ab0e
- Planned: gap 3, an operator counts once its ring shows in 59e2602fef3e4dccc67b141775b0851c72a8ab0e
- Planned: gap 4, a start counts once every row and column of keys has ink in 59e2602fef3e4dccc67b141775b0851c72a8ab0e
- Planned: gap 5, a result that cannot be written or a folder that stays locked fails the run in 59e2602fef3e4dccc67b141775b0851c72a8ab0e
- Planned: gap 6, the same scale at another size is compared with parts waiting in 59e2602fef3e4dccc67b141775b0851c72a8ab0e

## Round 1: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T07:28:39Z
- Candidate: 427e42d3a3f713fe091ea7cafca2a2e6846c3a20
- Effort: medium
- Lenses: adversarial, integration, source-defect, consistency, quality, optimization
- Lines: 36
- Digest: 969e6e7ec264ed74

## adversarial: needs-attention

1. **P2.** A startup hang can escape the 30-second deadline. `tests/limits_probe.py:99` calls synchronous `SetWindowPos` outside the watchdog. **Path:** Calculator creates a visible window and then stops processing messages before its first picture. **Evidence:** traced through `tests/limits_probe.py:63-68,92-101,151-166`. The watchdog only kills the process while `self.asked` is set. The startup deadline cannot run while `SetWindowPos` blocks, leaving the 120-second outer timeout in `tests/test_limits.py:36-37` to intervene. Reproduce by stalling the window thread immediately after showing the window.

## integration: needs-attention

2. **P2.** The private-memory limit cannot accommodate the supported 300 percent scale. `tests/limits.json:9` caps private memory at 10,412,441 bytes. **Path:** Run the resource probe on an active Standard window at 300 percent DPI. **Evidence:** traced from `src/window.c:7`, `src/surface.c:38-43` and pinned SDK `src/window.c:1426-1439`. The 960 × 1,443 window buffer and retained background alone require 11,082,240 bytes, before other allocations. `tests/test_limits.py:160-167` applies the same ceiling regardless of the reported DPI. The baseline was measured at 150 percent.

## source-defect: needs-attention

3. **P2.** The press check accepts a changed picture without establishing the specified pressed appearance. `tests/limits_probe.py:273` accepts any changed checksum in a small key region. **Path:** A drawing regression removes the 97 percent scale while retaining the brightness change. **Evidence:** traced through `design/SPEC.md:101`, `tests/limits_probe.py:191-203` and `tests/standard_tests.c:812-819,897-912`. Both comparison frames use the same renderer, so both lose the scale together. The remaining brightness change satisfies the real-window check. Reproduce by omitting the pressed transform at `src/paint.c:260-265` while retaining the pressed overlay.

## consistency: approve

## quality: needs-attention

4. **P1.** The timing probe can credit a picture before the required pixels appear. `tests/limits_probe.py:201-203` records elapsed time before reading either checksum. **Path:** Windows schedules a delayed readout repaint between the probe's null-message response and its pixel capture, particularly under processor contention. **Evidence:** ran a read-only `PYTHONPATH=tests python3 -B` harness calling `Probe.timed` with a simulated clock and delayed successful pixel readback. It returned `3.0` ms when verification completed at `120.0` ms. The same ordering applies to the waiting operator ring. A late picture can therefore satisfy the 50 ms gate.

5. **P3.** The probe rounds measurements before enforcing their ceilings. `tests/limits_probe.py:279,290` rounds the medians to tenths of a millisecond before `tests/test_limits.py:76` compares them. Reproduce with `python3 -B -c 'print(round(50.04,1),round(500.04,1))'`, which prints `50.0 500.0`. Both measurements exceed their limits and pass.

## optimization: needs-attention

6. **P2.** A keyboard-focused result followed by a digit press exceeds the press redraw budget. `src/standard.c:411,358-364` clears focus and invalidates the entire result rectangle alongside the pressed key. **Path:** Tab to the result, move the mouse over a digit, then press it without releasing. **Evidence:** traced through `src/standard.c:24-26,36-40,263-275` and `tests/standard_tests.c:847-850`. At 100 percent, the result's expanded rectangle alone occupies 310 × 66 pixels, or 13.29 percent of the 320 × 481 window. Neither the old nor new hover or pressed control is the result, so the test's applicable ceiling is 8 percent. The existing input sequence never combines these states.

7. **P2.** Batched input redraws identical readout rectangles repeatedly. `src/paint.c:428-433` paints every queued rectangle independently. **Path:** Several typed digits arrive before Windows services the paint on a busy computer. **Evidence:** traced through `src/standard.c:115-117,352-364`, pinned SDK `src/window.c:1376-1391,3949-3954` and `tests/standard_tests.c:1061-1064`. Five digits enqueue five identical 320 × 98 readout rectangles, drawing 101.87 percent of the window for one final picture. The batch test permits cumulative work and never checks that identical pending regions are consolidated.

The Windows executable and native frame tests could not be run in this read-only environment. The findings use the pinned source and the read-only checks described above.

LENS adversarial: findings
LENS integration: findings
LENS source-defect: findings
LENS consistency: clean
LENS quality: findings
LENS optimization: findings
HIGHEST: P1
OVERALL: needs-attention

- Implemented: gap 1, the probe moves the window without waiting for it and a window that hangs in its first picture is ended, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/limits_probe.py:99; python3 -m unittest tests.test_limits -> passed
- Implemented: gap 2, the memory limit follows the pixels of the scale, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/test_limits.py:83; python3 -m unittest tests.test_limits -> passed
- Implemented: gap 3, a pressed key is held to 97 percent of its size and 86 percent of its brightness, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/standard_tests.c:1031; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 4, the clock stops only once the right pixels were read, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/limits_probe.py:202; python3 -m unittest tests.test_limits -> passed
- Implemented: gap 5, medians are compared as measured and rounded only in the printed line, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/limits_probe.py:278; python3 -m unittest tests.test_limits -> passed
- Implemented: gap 6, a press that takes the focus from the result is drawn and held to the share of the result, in b73f052b90491a951a0e8bb770df8c26789c2141 at tests/standard_tests.c:1096; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed
- Implemented: gap 7, a part inside another part is drawn once, in b73f052b90491a951a0e8bb770df8c26789c2141 at src/paint.c:372; python3 -m unittest tests.test_engine.Engine.test_redraw -> passed

## Writer note: the round, and what was measured after it

- The three themes ran as `standard-tests.exe --redraw-light`, `--redraw-dark` and `--redraw-contrast`, each exit 0, on the code of b73f052b90491a951a0e8bb770df8c26789c2141.
- `tests/test_limits.py`: 13 tests passed. The real window at 150 percent, with every processor of the computer in use: hover 1.8, press 18.2, digit 8.9, operator 7.3 and start 187.5 ms, no processor time in 10 idle seconds, 9,297,920 bytes of private memory, 389,120 more after 1,000 actions than after 100, no more handles or drawing objects, a program of 3,449,344 bytes. The digit and the operator read higher than in the first table because the clock now runs until the right pixels were read.
- Planted in `src/paint.c` and caught: a pressed key that does not shrink, and equal parts that each take the other for drawn.
- Gap 6: leaving the result counts as in the plan, over 17 percent fails. The press itself stays at 8 where the result had no focus.

## Done-when check:

- Candidate: ad14f1c28463f876bbefedcfb061172a1e0256d5
1. [PASS] Measure input to picture -> python3 -m unittest -v tests.test_limits -> 144 DPI, medians of 27 on a full computer: hover 1.8, press 18.2, digit 8.9, operator 7.3 ms of 50, timed until the right pixels were read, with Windows delivering the picture; the planted whole redraw is over all four, the readout that comes 200 ms late is over the digit's limit, and an operator without its ring fails by name
2. [PASS] Keep the drawn background -> test_redraw -> kept until size, scale, theme, contrast, transparency, backdrop or activation change; a refused allocation draws directly with the same pixels and the next paint keeps it again; the planted old background is caught
3. [PASS] Copy only the asked part to the window -> test_redraw -> pixels outside the asked parts keep the planted colour
4. [PASS] Ask for only the changed parts -> test_redraw -> an unchanged move of mouse, pen or finger asks for nothing and returns unhandled; hover and press ask for the keys left and entered with their rings; a digit asks for the readouts and the keys that it switched; a refused part becomes the whole window
5. [PASS] Draw only the parts asked for -> test_redraw -> every partial picture equals a whole one pixel for pixel in light, dark and contrast, with and without the backdrop, active and inactive, at 100, 125, 150, 200 and 300 percent, from one to the next and at three other sizes of the same scale with parts waiting
6. [PASS] Feed that comparison -> test_redraw -> every control by mouse, touch and pen in each of those looks, a cancelled press, focus, a held digit, a notice that ends, long numbers, an error and its recovery, a menu, and another page and back; the planted key that is never asked for, the missing room for the ring and the neighbours not described are caught
7. [PASS] Count the pixels that each input makes the surface draw -> test_redraw -> rounded up, a hover or press stays within 8 percent and 17 where it enters or leaves the result, a digit or Backspace within 30 and the keys that it switched; exactly four inputs of each look may draw everything; the planted whole drawing with only the asked part copied fails
8. [PASS] Write every limit as a fixed number -> tests.test_limits -> missing, unknown and one above each fail by name, every shorter cut of a result is refused, and so are a result that cannot be written or closed, a failed probe with a complete file and a folder that stays locked; the program is 3,449,344 bytes of 3,793,715
9. [PASS] Measure start to first picture and 10 idle seconds -> test_program and test_planted_faults -> 187.5 ms until keys in every row and column have ink, idle 0 ms; the planted delay, the background without keys and the timer fail
10. [PASS] Compare private memory, handles, GDI and USER objects -> test_program and test_planted_faults -> no more handles or objects after 1,000 actions than after 100 and 389,120 bytes of the 1,048,576 allowed; every sum read back from the window; planted leaks of each kind fail, and a plus that takes away fails as "the sum of action 8 is wrong"
11. [PASS] End a program that does not answer -> test_a_program_that_goes_wrong_is_named_and_ended -> the programs that never show, hang in the first picture or stop answering a click or a picture each fail by name within 30 seconds, and no limit-faults.exe is left
12. [PASS] Record hover, press, digit, operator -> docs/performance.md -> a00befb, c89eec8 and this section side by side with SDK commit, scale and machine, and what the stricter clock reads

## Completion review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T08:20:07Z
- Candidate: ad14f1c28463f876bbefedcfb061172a1e0256d5
- Effort: low
- Lenses: plan-delivery, record
- Lines: 49
- Digest: 30fbc8c5a60f5140

## Part 1. Completeness

Reviewed `ad14f1c28463f876bbefedcfb061172a1e0256d5` against D01 T02 §29. The candidate is incomplete under the two assigned lenses.

1. **present** Input-to-picture timing, 27 samples, pressed pixels, digit readback and operator ring verification. `tests/limits_probe.py:191-204,259-278`.
2. **present** Retained background, invalidation and allocation recovery. `src/surface.c:25-43`, `tests/standard_tests.c:1223`.
3. **present** Partial surface copying and preservation of surrounding pixels. `tests/standard_tests.c:test_redraw` through `tests/test_engine.py`.
4. **present** Changed-control invalidation and unchanged pointer handling. `src/standard.c:352-364`, `tests/standard_tests.c:862-883`.
5. **present** Partial-versus-whole rendering comparisons across scale, appearance and activation changes. `tests/standard_tests.c:1166-1225`.
6. **present** Input sequences, cancellation, focus, error recovery, menus and page changes. `tests/standard_tests.c:1061-1165`.
7. **present** Drawn-pixel budgets and enabled-control allowances. `tests/standard_tests.c:847-874`.
8. **present** Fixed limits, result validation, truncation, write failure and locked-folder tests. `tests/test_limits.py:49-76,102-184`.
9. **present** Startup measurement and detection of missing keypad ink. `tests/limits_probe.py:104-116,281-289`.
10. **missing-in-scope, P1** The idle requirement can pass after failing its prescribed two-of-three measurement. The outer retry takes the minimum of separate idle rounds.
11. **present** Memory, handle, GDI and USER growth checks with planted faults and arithmetic readback. `tests/limits_probe.py:227-245,297-303`, `tests/test_limits.py:207-220`.
12. **present** Unresponsive-program detection and termination tests. `tests/test_limits.py:222-239`.
13. **missing-in-scope, P3** The performance document leads with superseded measurements and does not identify the final measured Calculator commit in its comparison table.
14. **missing-in-scope, P2** The committed review record does not establish the required post-commit SDK proof and native design checkpoint.

The section introduces no independent commands, settings, persistent user data or undo operations. Its commit checkbox and implementation-order stamp remain outside this assessment.

## Part 2. Excellence

The directly evidenced alternative is Calculator `c89eec8` with the SDK's cheaper corners alone, measured on the same machine in `docs/performance.md:7-24`. The evidence does not establish superiority over Microsoft Windows Calculator.

1. **in-scope, P3** The published comparison does not establish the final implementation's advantage using the final timing methodology. Target a same-machine comparison of the baseline and final implementation using Windows-delivered painting and verified pixel readback, with exact commit identifiers. This shares the performance-record gap below.

A broader competitive benchmark falls outside the assigned plan-delivery and record lenses.

## Gap list

1. **P1.** Idle retries can erase a failed two-of-three result. `missing-in-scope`
   Class: idle-round-retry
   Path: An intermittent background timer consumes processor time during two of the first three idle spans, then becomes inactive during a subsequent measurement.
   Evidence: ran `IMPOSSIBLE_BUILD=. PYTHONPATH=tests python3 -B -c "from test_limits import steady; print(steady(iter([{'idle_cpu_ms':15.6},{'idle_cpu_ms':0}]).__next__,{'idle_cpu_ms':0}))"` and obtained `{'idle_cpu_ms': 0}`. `tests/limits_probe.py:247-256` already performs the prescribed majority decision. `tests/test_limits.py:91-98,201` subsequently discards that failure. Enforce the idle majority independently of latency retries and add a regression for this sequence.
2. **P2.** Required post-commit verification lacks candidate-bound evidence. `missing-in-scope`
   Class: candidate-checkpoint-evidence
   Path: The writer presents the section for completion after changing rendering and measurement behavior in `b73f052`.
   Evidence: traced `todo/01-calculator/TODO-02-windows-11-design.md:1030` against the committed `docs/reviews/01-calculator/D01-T02-s29.md:112-117`. The record reports targeted redraw and limits tests without the required successful SDK proof or `python3 tools/check_native.py Standard inactive-window` result. The uncommitted Done-when additions also omit those outcomes. Record both results against the reviewed code.
3. **P3.** Published performance measurements predate the final timing correction. `missing-in-scope`, `in-scope`
   Class: stale-performance-record
   `docs/performance.md:3,11-16,32` leads with a 3.3 ms digit measurement, while `docs/reviews/01-calculator/D01-T02-s29.md:114-115` records 8.9 ms after the clock correction. Publish the current measurements, identify the measured commit explicitly and compare both implementations using the same final probe.

I inspected the committed candidate and distinguished the uncommitted review additions. Windows native execution was unavailable in this read-only environment. No files were modified.

LENS plan-delivery: findings
LENS record: findings
HIGHEST: P1
COMPLETION: gaps

- Implemented: gap 1, a round in which the idle window worked stays over whatever the next rounds say, in f999c01ea3bf81d634421f3ac7f32fd13142c834 at tests/test_limits.py:96; python3 -m unittest tests.test_limits -> passed
- Implemented: gap 3, the three builds were measured again in turn with the final probe and the table names its commit, in f999c01ea3bf81d634421f3ac7f32fd13142c834 at docs/performance.md:16; python3 -m unittest tests.test_limits -> passed

## Writer note: found on GitHub's machine

The first run of the suite on a hosted Windows machine (run 51287188212) had 63 of 64 tests pass or skip. The program that hangs in its first picture was named "stopped answering" instead of "did not show its keys": a window that has not drawn yet shows what stood at its place before, and the keys of another window counted as its own. Since ff510443d713681b819f50d0ea570eec69990ff2 a start counts once nothing waits to be drawn, the program answers and the keys have ink. All 14 tests of `tests/test_limits.py` pass with it here, start 171.9 ms.

## Writer note: the proof of the reviewed code

`python3 ../SDK/tools/prove.py .` on b53d487efc947db507b0f9b51e7d01f5e307edb6 ended with "Ran 64 tests in 1146.522s, OK (skipped=2), proved on Windows: Calculator b53d487". On the build it made, `python3 tools/check_native.py Standard inactive-window` said "4 frames and 2 layouts match, and every planted difference is caught". The program's own code (`src/`, `engine/`) has not changed since b73f052. The same commit passed the whole suite on a hosted Windows machine, run 51290929744: 64 tests, 4 skipped.

- Implemented: gap 2, the whole proof and the frame comparison are recorded against the reviewed code, in b53d487efc947db507b0f9b51e7d01f5e307edb6 at tests/limits_probe.py:102; python3 ../SDK/tools/prove.py . -> passed

## Reconciliation review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T09:27:35Z
- Candidate: 5b8b9caf3750db74d3f3514a1ad6c8f8e75fa85e
- Effort: low
- Lenses: adversarial, integration, plan-delivery, record
- Lines: 21
- Digest: ade0c7ea8e2d19a0

1. **closed.** Idle retries preserve a failed majority.
   Class: idle-round-retry
   `tests/test_limits.py:96` retains the maximum idle result across retries. The regression at `tests/test_limits.py:195` passed independently. The implementation record at `docs/reviews/01-calculator/D01-T02-s29.md:196` resolves to the verified commit.

2. **closed.** Candidate-bound verification is recorded.
   Class: candidate-checkpoint-evidence
   `docs/reviews/01-calculator/D01-T02-s29.md:205` records successful SDK proof and native comparison against `b53d487`. The implementation line at `docs/reviews/01-calculator/D01-T02-s29.md:207` identifies that commit. Only the review record changed afterward.

3. **closed.** Published performance measurements reflect the corrected timing method.
   Class: stale-performance-record
   `docs/performance.md:7` and `docs/performance.md:11` identify the methodology and measured commits. The updated timings appear at `docs/performance.md:13`, with earlier measurement exceptions disclosed at `docs/performance.md:32`. The implementation record at `docs/reviews/01-calculator/D01-T02-s29.md:197` resolves correctly.

The §29 contract is unchanged. No new regression or weakened test was identified. Windows execution was assessed from the supplied gate evidence.

LENS adversarial: clean
LENS integration: clean
LENS plan-delivery: clean
LENS record: clean
HIGHEST: none
RECURRING: none
RECONCILIATION: complete
