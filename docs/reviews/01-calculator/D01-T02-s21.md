# D01 T02 §21: Keep on top

## Plan self-check:

1. Yes. A window that others cover, a place that is forgotten, a sum that starts anew, half a change and a wrong pixel each fail a named test.
2. Windows can refuse the size, the limit of the size or the order of the windows; each step is planted to fail in both directions.
3. None known. What is kept for the next start is §22's, which depends on this section.
4. The keypad, the clipboard and the partial drawing are those of Standard; the caption's button is a control of the SDK's caption as the app icon is.
5. `src/small.c` is new. `engine/layout.c` has the small keypad since D01 T01; nothing else owns this window.
6. No stored data and no setting. Both places live as long as the program.
7. 100 to 300 percent, both themes, contrast, active and inactive, mouse, touch, pen and keyboard are pressed in the tests.
8. A change that is refused halfway leaves the window that was there.
9. The window's side is the SDK's and is proved on WSL and Windows by `prove.py` and on GitHub.
10. No input from outside but the clipboard, which `src/clipboard.c` already judges.
11. Yes, each item has its action, path, `Done when:` and substitute.
12. Nothing is written to disk.
13. Yes: refused changes, scales, held buttons and the clipboard.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T14:12:59Z
- Candidate: 86204e46eda69dca17d4064aded93e3933ff9378
- Effort: medium
- Lenses: plan
- Lines: 26
- Digest: 379603800fbd2e5b

1. **P1.** Clipboard exchange can silently change the calculation. §21 lines 795 and 807 must include arbitrary untrusted clipboard text in the threat model and require §13's exact exchange, rejection, contention and recovery tests in compact mode. Add §13 as a dependency or explicitly build its required behaviour here. **Path:** A user copies a recurring result or pastes malformed or localized text during a pending calculation. **Evidence:** traced `design/SPEC.md:113`, `todo/01-calculator/TODO-02-windows-11-design.md:49,57,566-574`. §13 explicitly assigns compact exchange to §21, whose generic copy-and-paste check can pass with rounded values.

2. **P1.** Switching views can lose calculation state. §21 lines 805-807 need continuation tests for exact results, repeated equals, pending operands, errors, memory, history and transfers to Scientific, including a return from compact mode. **Path:** A user enters a number in the small calculator and presses Alt+2, or switches views before repeating equals. **Evidence:** traced `src/window.c:160-189,207`. The operand transfer explicitly requires `STANDARD_PAGE`. Checking the displayed entry and waiting operator alone misses a stale operand or lost repeat state.

3. **P1.** Input tests can pass with incorrect or inactive controls. §21 line 809 compares partial and complete redraws without requiring the expected calculation, focus destination or activation count. Assert each visible key's effect, omitted keyboard operations, memory shortcuts, repeat timing, cancellation and suppression of held input across transitions. **Path:** A user holds a digit, switches views, loses focus or releases a touch over another key. **Evidence:** traced `design/SPEC.md:101,119-122`, `src/standard.c:529-535`, `src/window.c:193-199`. Both pictures can agree while the calculator ignores a key or applies it twice.

4. **P2.** Escape conflicts with the approved keyboard contract. §21 lines 805 and 810 assign it to returning to full view without resolving the existing Clear binding. Define the approved precedence for menus, held controls, Clear and returning, and test each through actual keyboard events. **Path:** A user presses Escape to clear a compact calculation or dismiss its Copy menu. **Evidence:** traced `design/SPEC.md:70,119`, `design/calculator.html:369-370`, `docs/guide/keys.md:23,47-48`. The approved design and existing guide assign Escape to Clear.

5. **P2.** The compact return button lacks an interaction contract. §21 lines 803-805 need native hit testing, keyboard focus and activation, mouse, touch and pen cancellation, and proof that caption dragging and native buttons remain usable. **Path:** A user taps the return button, drags beside it or reaches it using Tab. **Evidence:** traced `todo/01-calculator/TODO-02-windows-11-design.md:435-437`, `design/calculator.html:348`, `src/window.c:320-326`. §10 explicitly leaves this button to §21. A matching picture cannot establish its hit region or keyboard operation.

6. **P2.** Pane and navigation transitions are unspecified. §21 lines 804-806 must define and test entry with History or Memory open, pane suppression and restoration, Alt+H, and all four Alt+digit destinations, including their focus and placement. Coordinate these obligations explicitly with §§14-15. **Path:** A user pins Standard with a docked or overlaid pane, then uses a navigation shortcut. **Evidence:** traced `design/calculator.html:319,345,366`, `design/SPEC.md:105,119`, `todo/01-calculator/TODO-02-windows-11-design.md:50-51,57,613,637-638`. The design suppresses the pane while pinned, and the section's single page-switch check cannot establish the other transitions.

7. **P2.** Window limits and placement recovery lack enforceable tests. §21 lines 795 and 804-806 need attempts below 248, above 400 and outside the fixed height, maximize and restore attempts, live DPI changes, insufficient work area and restoration after a monitor disappears. Define a reachable fallback when the saved rectangle no longer fits. **Path:** A user moves the pinned calculator between differently scaled screens or disconnects a monitor before returning to full view. **Evidence:** traced `design/SPEC.md:74`, `engine/layout.c:140`, `todo/01-calculator/TODO-02-windows-11-design.md:916-917`. The layout rejects invalid dimensions. Testing two accepted widths and remembered coordinates cannot prove Windows enforces the limits or keeps the window accessible.

8. **P2.** Partial transition failure lacks a rollback proof. §21 line 808 must inject refusal at each mutation in both directions, including restoration of a maximized window, and verify actual minimum and maximum limits, topmost status, placement, input state and subsequent recovery. Specify recovery when a compensating Windows operation also fails. **Path:** Windows accepts a size change and subsequently refuses the stacking or placement change. **Evidence:** traced `src/window.c:160-161,190-208` and `todo/01-calculator/TODO-02-windows-11-design.md:808`. The stated checks permit a restored-looking window that remains topmost or constrained to compact dimensions.

9. **P2.** Compact result behaviour is missing from acceptance. §21 lines 803, 807 and 809 need long-number fitting and scrolling, localized and ungrouped display, error presentation and recovery, result-click feedback, Copy menu access and disabled state, and focus restoration. **Path:** A user calculates a long result, encounters division by zero or opens the result menu in the small window. **Evidence:** traced `design/SPEC.md:80,86,113`, `src/paint.c:42,83,110`, `src/standard.c:355,489,508`. Existing result behaviour is explicitly gated on Standard. A single fixture and short decimal continuation cannot expose these omissions.

10. **P2.** The build and capture steps omit required integration. §21 lines 799, 803 and 813 must register `src/small.c` in the shared build sources, populate the compact capture with the approved calculation and complete element list, and promote Keep on top from a partial shell to a full comparison. **Path:** The documented build and native acceptance commands run against the new implementation. **Evidence:** traced `CMakeLists.txt:16-18,31`, `src/capture.c:64,245`, `tests/test_window.py:165,212-229`. The existing capture includes body elements and initializes the example only for Standard. The window test treats compact mode as a shell with no first-row items.

11. **P2.** The public-documentation checkpoint cannot pass as ordered. §21 lines 810-813 must add the required `keep-on-top` screenshot and registration, update the public test's single-working-page assumption, and verify the working README status against the completed section at the appropriate workflow stage. **Path:** The implementer marks Keep on top as working and runs `tests/test_public.py` before stamping §21. **Evidence:** traced `app.json:42-44`, `tests/test_public.py:121-128,206-215,285-287`, `todo/01-calculator/TODO-02-windows-11-design.md:57`. The test derives working status from the completion checkbox and expects only Standard when checking missing screenshots.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1, foreign clipboard text stands in the threat model and a third a refused text and a paste are tested in the small window while retries stay with §13 in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 2, each state of a sum goes on in both directions as without the change and Alt with 1 to 4 hands over what Standard would in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 3, an item of its own presses every key and holds keys and buttons through the change in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 4, Escape clears a sum everywhere and goes back only from an empty small calculator in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 5, the button in the title bar has an item of its own with mouse touch pen keyboard dragging and the native buttons in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 6, the pane does not exist yet so section 15 closes it in the small window and all four pages are opened from there in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 7, refused sizes a change of scale and a place on no screen are in the items in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 8, each step is refused in both directions also for a maximized window and a refused way back ends the program in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 9, long numbers errors Copied and the menu have an item of their own in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 10, the source list the capture and the whole comparison are named in 3be8e7071921fd2792cf027cb612882e36335f9d
- Planned: gap 11, the pictures are made and the state changes in the commit of the stamp in 3be8e7071921fd2792cf027cb612882e36335f9d
