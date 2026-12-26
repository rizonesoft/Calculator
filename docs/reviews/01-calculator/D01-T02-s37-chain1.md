## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: agy
- Writer model: gemini-pro-orchestrator-neon
- Run: 2026-12-26T22:00:42Z
- Candidate: 0c48353d3916a4b8bde1b3b3c18cd7e6fb88063b
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: 3aff61764a0b6c14

1. **P1.** The checkpoint can pass with an incorrect carry indicator. §37 lines 1503, 1506 and 1509, submitted design lines 14–16. Path: A user adds `FF + 1` in unsigned BYTE mode and then rotates through carry. Evidence: traced `src/capture.c:349-362`, `design/SPEC.md:163-164` and `tests/test_engine.py:24-30`. Both committed captures exercise OR with carry clear. The proposed third capture proves only addition. Require rendered-label assertions before and after both `RCL` and `RCR`, with independently calculated results and carry values, including chained operators, repeated equals and zero-count operations. Exercise the actual menu commands and verify partial redraw against full redraw. A label that updates only on addition must fail.

2. **P2.** The fixed threat model omits carry-state integrity and recovery. §37 line 1498, submitted design lines 12 and 15. Path: A user resumes a stored Programmer calculation, encounters a failed save, or recalls a value after setting carry. Evidence: traced `engine/store.c:264-268`, `engine/prog.c:290-293`, `tests/standard_tests.c:8816-8840` and `TODO-02-windows-11-design.md:968-995`. Expand the committed model to cover carry-changing and preserving operations, rollback, restart and damaged or unavailable storage. Verify the displayed flag after Store read-back and explicitly assign interrupted writes, sharing violations, full disks and recovery to §22, including carry in its recovery assertions.

3. **P2.** The proposed reflow can put a read-only label inside an active control. §37 lines 1493, 1503 and 1506, submitted design line 15. Path: A user enlarges Windows text, then touches the right-aligned carry sub-row. Evidence: traced `src/programmer.c:821-841,876-903,1008-1026` and `src/window.c:159-161`. The existing strip controls occupy the entire `strip_h`. Growing that height without separating their rectangles makes the carry area part of the signedness or word-size target. Specify shared geometry for painting, hit testing, focus and window sizing. Reserve the sub-row whenever measured widths require it, including below 150%, and test that clicking carry changes nothing.

4. **P2.** The indicator has no screen-reader contract. §37 lines 1495 and 1506, submitted design line 15. Path: A screen-reader user needs the incoming flag before choosing a through-carry rotation and the outgoing flag afterwards. Evidence: traced `TODO-02-windows-11-design.md:25-27,1000-1030` and `design/SPEC.md:123`. A painted `NO_CONTROL` item alone supplies no accessible value or announcement. Specify a discoverable read-only carry status, its initial value and change notifications without duplicate result announcements or extra Tab stops. Explicitly assign SDK bridge implementation and Windows client assertions to §23.

5. **P2.** The High Contrast foreground is unsuitable for guaranteed readability. §37 lines 1493 and 1506, submitted design line 14. Path: A user reads `Carry 1` with a Windows contrast theme enabled. Evidence: traced `design/SPEC.md:59,126-128` and `src/colours.c:35-51`. The proposed highlight colour is a selection background token, with no guaranteed contrast against the window background. Use the system window-text foreground for the read-only status, retaining digit and weight cues, or specify a validated foreground/background pair. Test actual rendered readability in all four palettes.

6. **P2.** The interactive design omits the operations the feature is intended to explain. §37 lines 1495 and 1502, submitted design line 14. Path: A user follows the working design to inspect carry through `RCL`, `RCR` or arithmetic right shift. Evidence: traced `design/calculator.html:295-301,386-388` and `design/SPEC.md:82`. The proposed JavaScript operation list still excludes all three. Add their menu activation and carry semantics, including error clearing, CE preservation and repeated equals. Exercise the interactive sequence independently of seeded screenshot states.

7. **P2.** Undo and recovery have no visible-state assertions. §37 lines 1503 and 1506, submitted design lines 12 and 15. Path: A user narrows a word, restores it with Ctrl+Z, or encounters a history allocation failure during a carry-changing operation. Evidence: traced `src/programmer.c:563-587,620`, `engine/prog.c:269-293` and `tests/standard_tests.c:8183-8204`. Require the restored indicator, value and pending operation to agree with the restored snapshot. Distinguish ordinary CE from error recovery, and verify that rejected operations never leave a speculative flag visible.

8. **P2.** The approval and fidelity checkpoint is incomplete. §37 lines 1487, 1493-1494, 1502 and 1505, submitted design lines 10-16. Path: An implementer follows the committed checklist and records approval against updated keypad pictures while leaving Bits or the working design unchanged. Evidence: traced `design/check_design.py:54-70,277-291` and `design/SPEC.md:163-164`. Reconcile the outstanding approval instruction with Oliver Grant's recorded direction. Require the working design, both existing states, the carry-set state, corresponding layouts, and the binding real-size visual verdict before native implementation. Record the actual decision without attributing it to Derick.

9. **P3.** The design does not guarantee a stable indicator width. §37 line 1506, submitted design lines 14-15. Tabular digits equalize digit advances within a font weight. They do not guarantee equal widths for Regular and Semibold text. Reserve the larger measured label width and assert unchanged neighbouring rectangles across carry transitions. Windows 11 Calculator is the strongest direct alternative. Beat it with an immediately readable, stationary carry value in both keypad and Bits views, including while a rotation is pending, without an extra action or focus change.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention
