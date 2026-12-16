## Plan self-check:

1. Compare native results to the exact engine and both compact frames to frozen references. Prove a one-pixel change fails.
2. Refuse invalid clipboard or PNG input and preserve calculation state and prior captures.
3. Section 3 supersedes the initial gap and memory geometry. Other modes and the pane have named owners.
4. Checked the SDK window sample, clipboard header and measured tier checker. Clipboard requires tier 2.
5. src/main.c is the startup stub. src/standard.c and tools/check_frames.py are new.
6. Keep existing key events, tests and frozen design bytes until the approved SDK symbol is available.
7. Test move-out, focus loss, malformed text, unavailable clipboard, boundary sizes, bad images and retry.
8. UI events run on the window thread. Each test owns its scratch output, with exclusive creation.
9. Native Windows UI uses SDK APIs. Python 3 reads PNG captures in WSL.
10. Refuse linked or special files and preserve the approved references.
11. Standard interaction, geometry, symbols, ABI and frame checks trace to the design contract and SDK.
12. Keep prior results on refusal. Verify successful retries and clean up window state on termination.
13. Platform, tool versions, concurrency, filesystem, memory and event sources are included.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-16T19:20:48Z
- Candidate: f925d0e7d24a72bcbd0bd6ed34a2f0caf5375a17
- Effort: medium
- Lenses: plan
- Lines: 30
- Digest: ba7ed5ebd45cb316

1. **P1.** Paste has no defined transaction into the Standard engine. Path: A user enters `10 +`, pastes `1,234.5`, then presses Enter, or pastes a signed exponent or a value exceeding the entry limit. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:137,141`, `engine/display.h:32-34`, `engine/standard.h:7,21-43` and `engine/standard.c:154`. The parser returns a `Num`, while Standard exposes only key-driven entry with a 32-digit limit. Add an atomic engine operation for replacing the current operand, define pending-operation and repeated-equals behaviour, and test exact conversion, overflow refusal, unchanged state and retry. A standalone successful paste does not prove these paths.

2. **P1.** Native interaction tests have no executable checkpoint. Path: A Windows build passes its engine tests while Calculator starts with disconnected buttons, missing keyboard handlers or incorrect event dispatch. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:126,136-137,149`, `CMakeLists.txt:9-10` and `tests/test_engine.py:12-29`. The existing test launches only `engine-tests.exe`. Specify the native test driver, its registration, launch command, observable readback and expected results. Require the checkpoint to fail if the window cannot launch, an interaction is skipped or a production handler is disconnected.

3. **P1.** Pixel acceptance can consume stale or unrelated captures. Path: A developer reruns the checkpoint after changing Calculator while matching images remain in `build/native-frames`. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:124,145,149` and `design/SPEC.md:58-62`. The checkpoint consumes a fixed directory without specifying how the current executable produces its captures. Add a native capture command, fresh per-run output, candidate and executable identification, and a required handoff to the comparator. Reject stale, incomplete or substituted capture sets.

4. **P1.** Cancellation and repeat can apply unintended calculations. Path: A user holds Backspace, loses capture, switches windows, touches another key or releases outside the window. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:126,140`, `design/SPEC.md:40,63` and pinned SDK `include/impossible/window.h:59-72,83`. Leaving a key covers only one cancellation path. Define repeatable keys, activation timing, contact ownership, cancellation on capture or focus loss, and suppression of duplicate touch and keyboard activation. Test that cancellation stops repeat and that subsequent release cannot commit another action.

5. **P1.** Allocation failure has no required behavioural proof. Path: Windows runs short of memory during initialization, an arithmetic operation, display formatting or paste. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:124-126,149`, `engine/standard.h:38-43` and `engine/keys.c:32-35`. The engine explicitly returns allocation failure separately from ordinary calculator errors. Require the window to consume that failure, preserve the calculation and memory, provide readable feedback and permit retry. Inject failures at the native integration boundary and verify recovery.

6. **P1.** The threat model omits ordinary capture and evidence storage failures. Path: A capture or difference image encounters a full disk, interrupted write, locked destination or process termination. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:124,145,149` and `design/SPEC.md:62`. Extend the threat model and checker contract to cover these conditions. Require failed or incomplete evidence writes to invalidate the run, preserve existing artifacts and permit a fresh retry. Test interrupted and refused writes.

7. **P2.** Clipboard failure coverage stops short of the production adapter. Path: Another application locks, clears or changes clipboard text while Calculator copies or pastes. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:124-126,141,144` and pinned SDK `include/impossible/clipboard.h:15-25,49-64`. Specify Ctrl+C, Ctrl+V and result activation, distinguish unavailable, empty, malformed, oversized and failed clipboard operations, and test feedback, unchanged calculation and successful retry. Exercise the production adapter through an isolated clipboard boundary. A successful grouped paste and a failed copy leave the read-failure paths unproved.

8. **P2.** The compact memory controls can remain partially wired. Path: A user stores zero, recalls it, adds or subtracts another value, clears memory or invokes a disabled shortcut. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:126,143-144,171`, `design/SPEC.md:9,13`, `engine/layout.c:6` and `engine/standard.c:327-353`. Require native tests for MS, MR, M+, M− and MC, their shortcuts, the stored-memory indicator including zero, disabled MC/MR and re-enablement. The later pane section does not establish these compact-window checks.

9. **P2.** Standard keyboard and editing coverage has no complete acceptance matrix. Path: A user invokes a unary operation, shifted symbol, numpad key, Delete, Escape or repeated equals outside the four reference calculations. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:119,126,136-140`, `engine/layout.c:5-12` and `engine/keys.c:16-29`. Specify native expected results for every Standard action and shortcut, including both Enter sources, unrelated modifiers, partial decimal input, CE versus C, Backspace, chaining, repeated equals and fresh-input error recovery. The unspecified keyboard walk can pass with only basic arithmetic working.

10. **P2.** Native window management and accessibility lack acceptance checks. Path: A Windows user moves, resizes, minimizes, maximizes or closes Calculator, navigates without a mouse or uses assistive technology. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:132-144` and `design/SPEC.md:3,9-13,38-40`. Add working native window commands, keyboard traversal and activation, accessible control names and disabled states, readable expression/result/error information and focus restoration. Verify the Backspace accessible name and define the unavailable mode and history controls until their named destination sections land. Static chrome can satisfy both compact images.

11. **P2.** Scaled, touch and interaction-state acceptance is underspecified. Path: A user moves Calculator between monitors, resizes it, enables high contrast or operates it by touch. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:139-144,149`, `engine/layout.c:52-66` and `design/SPEC.md:13-15,38-40,63`. Require native checks at 125%, 150%, 200% and 300%, live DPI changes, minimum and insufficient sizes, system contrast colours, hover, press, focus, touch boundaries, unclipped text and recovery after resize. Two static 96 DPI frames and engine rectangle tests cannot establish these behaviours.

12. **P2.** Display fitting lacks a native measurement and precision oracle. Path: A user enters a long grouped value, produces a rounded fraction or resizes while the full result cannot fit. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:90-96,126,139-144`, `engine/display.h:27-38` and `design/SPEC.md:11,60`. Specify native full-string measurements, the two-place result policy, preservation of partial entry, visible expression suffix, scrolling controls and restoration when space returns. Assert displayed and copied bytes independently, including `1,435.20` and a no-fit value. Scrolling alone does not prove that every digit remains accessible.

13. **P2.** The Backspace artwork transition conflicts with frozen pixel references. Path: The approved SDK glyph becomes available with a different outline and the builder refreshes frames to make the comparison pass. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:146`, `design/SPEC.md:38,58` and `design/check_symbols.py:10-17`. Ran `python3 design/check_symbols.py`, which reported `All five symbols match the SDK pin.` Backspace is absent from that check and the current pin lacks CalculatorBackspace. Define the approved reference migration separately from implementation output, extend the artwork checker to include Backspace, and require the reviewed SDK pin and corresponding approved frames before claiming parity.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention
