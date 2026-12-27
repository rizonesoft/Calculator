---
schema_version: 1
id: windows-11-design
domain: 01-calculator
status: active
title: "TODO-02 -- Calculator on Windows 11"
---

# TODO-02 -- Calculator on Windows 11

> **Goal:** Every page of the approved design runs on the finished engine, in the real Windows 11 window, and nothing the design shows is missing.

> **Current state:** Measured 2026-12-17 at `7f05ad4`. The engine is finished but for dates, a list of memory values and removing one history entry. `src/standard.c` and `src/paint.c` draw the Standard page of the design before this one, with Lato, a painted header and a private Backspace outline; pressing, holding, cancelling and repeating work and are tested. Scientific, Programmer, Converter, dates, settings and the small window have no page. T01 §1 and §2 are shipped; its other sections were withdrawn for these.

## Inputs

- [Design contract](../../design/SPEC.md), [live design](../../design/calculator.html), [frames](../../design/frames/) and [every element](../../design/layout.json).
- `engine/*.h`: what the pages drive. `docs/os-roadmap.md`: what Impossible OS asked for.
- `tools/sdk_needs.json` and `tools/sdk_ready.py`: the SDK controls each window section waits for. Such a row becomes ready by itself when the SDK stamps them.
- -> XREF: D01 T01 §1 -- the keypad and key map this builds on
- -> XREF: D01 T03 §1 -- the README, pictures, guide and website that §27 refreshes for the release

## Outcome

- Every state of `design/` passes against the built program in both themes.
- Four calculators and twelve converters work by pointer, touch, keyboard and screen reader.
- What was typed, kept and set survives a restart and a damaged file.

**Adjacency:** list=applicable @ D01 T02 §15; document=not-applicable (a result is copied, not printed); settings=applicable @ D01 T02 §20; reporting=not-applicable (nothing is counted for a person); notifications=not-applicable (it never interrupts); permissions=not-applicable (it reads and writes only its own file in the user's folder); audit=not-applicable (no shared record exists); exchange=applicable @ D01 T02 §13; reverse=applicable @ D01 T02 §12

**Adjacency rationale:** History is the list. Copy and paste is the exchange. Backspace, CE and using an entry again are the ways back.

## Implementation Order

| Order | Section | Deliverable | Depends On | Status |
| ----- | ------- | ----------- | ---------- | ------ |
| 1 | §1 | Keypads of the approved design | T01 §1 | [x] |
| 2 | §2 | Several values in memory | T01 §1 | [x] |
| 3 | §3 | History of a thousand | T01 §1 | [x] |
| 4 | §4 | Dates | -- | [x] |
| 5 | §5 | Converter results | T01 §2 | [x] |
| 6 | §6 | Everything that is kept | §2, §3, §5 | [x] |
| 7 | §7 | Native frames and layouts against the design | -- | [x] |
| 8 | §8 | Selenium UI and the colours of the contract | §7 | [x] |
| 9 | §9 | Window, first row and pages | §7, §8, §1 | [x] |
| 10 | §10 | Windows 11 title bar | §9 | [x] |
| 11 | §11 | Standard | §9, §2, §12 | [x] |
| 12 | §12 | Backspace symbol | §9 | [x] |
| 13 | §13 | Copy and paste | §11, T01 §2 | [x] |
| 14 | §14 | Navigation pane | §11, §5 | [ ] |
| 15 | §15 | History and memory pane | §11, §3, §2 | [x] |
| 16 | §16 | Scientific | §13, §15 | [x] |
| 17 | §17 | Programmer | §13, §15 | [x] |
| 18 | §18 | Converter | §14, §5 | [ ] |
| 19 | §19 | Date calculation | §14, §4 | [ ] |
| 20 | §20 | Settings | §14, §6 | [ ] |
| 21 | §21 | Keep on top | §11, §10, §29 | [x] |
| 22 | §22 | What waits for the next start | §6, §20, §21, §19, §17, §16 | [ ] |
| 23 | §23 | Screen reader | §14, §15, §16, §17, §18, §19, §20 | [ ] |
| 24 | §24 | Resize and maximise | §22 | [ ] |
| 25 | §25 | Every scale, contrast and size | §24, §10, §13, §18 | [ ] |
| 26 | §26 | Answers to the OS roadmap | §25 | [ ] |
| 27 | §27 | Endurance, notices and the archive | §23, §26 | [ ] |
| 28 | §28 | The operator's look | §27, §32, §33, §36, §37, §38, §39, §40, §41 | [ ] |
| 29 | §29 | Speed and resource limits | §10, §11, §31 | [x] |
| 30 | §30 | Build and test on GitHub | §31 | [x] |
| 31 | §31 | The SDK's shared limits | §10, §11 | [x] |
| 32 | §32 | Per-entry memory arithmetic | §15 | [x] |
| 33 | §33 | Scientific live preview | §16 | [x] |
| 34 | §34 | Scientific multilevel undo and redo | §16 | [x] |
| 35 | §35 | Busy clipboard async retry | §13 | [x] |
| 36 | §36 | Scientific diagnostic error hints | §16 | [x] |
| 37 | §37 | Programmer carry indicator | §17 | [x] |
| 38 | §38 | Programmer persistent shift mode | §17 | [x] |
| 39 | §39 | Scientific undo and redo commands | §34 | [ ] |
| 40 | §40 | Pending clipboard retry indicator | §35 | [ ] |
| 41 | §41 | Cause-specific clipboard paste refusal notices | §35 | [ ] |
| 42 | §42 | Scientific combined exact and approximate preview | §33 | [ ] |
| 43 | §43 | Host comparative benchmark against Qalculate! | §33 | [ ] |
| 44 | §44 | Direct pointer and touch single-bit rotate discovery | §38 | [ ] |

## 1. Keypads of the approved design

> **Started:** 2026-12-17T02:29Z

`engine/layout.c` has the keypads of the design before this one. The measures, two bottom rows and the programmer's keys changed.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Corrected 2026-12-17:** Start with `engine/layout.h` and `engine/keys.c`. Expose Converter and small-window key actions, Scientific editing actions and literal expression input. Keep the Standard consumer working, moving new pages and window-level commands to their existing sections. Test percentage versus remainder, reciprocal, square, sign, CE within expressions, clear and Backspace with evaluated results. Independently verify the shortcuts in the contract including F9, memory chords, typed Scientific letters, modifiers, keypad aliases, Programmer percent and all four hidden small-window actions.

**Corrected 2026-12-17:** Compare all five keypad identities and boxes against `design/layout.json` after translating local coordinates to the client origin. Keep fractional edges to the contract's half-pixel tolerance before rasterization. Include both fixed memory strips and the vacant Converter cell. Prove scaled gaps, full bounds, even growth within pixel rounding, fixed small dimensions and below-minimum rejection. Retain invalid input coverage. Prove independent failures for placement, action and shortcut substitutions, accepting a disabled digit and uneven resizing.

**Build order:**

1. Change `engine/layout.c`. Done when: every key is where `design/layout.json` has it.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Set Standard, Scientific, Programmer, Converter and the small window by `design/SPEC.md` "Keypads" in `engine/layout.c`. Done when: every key box equals `design/layout.json` at 96 DPI. Cheaper substitute: stretching one grid.
- [x] Give Scientific its last row of brackets, power, factorial, absolute value and remainder. Done when: each key inserts what the engine evaluates. Cheaper substitute: three wide keys.
- [x] Give Programmer its 36 keys, digits of a smaller base disabled. Done when: the table of four bases passes. Cheaper substitute: hiding them.
- [x] Grow all keys evenly in a larger window. Done when: 1,000 sizes from 100 to 300 percent have no gap but four pixels, three in the small window, and no key under its least size. Cheaper substitute: a fixed size.
- [x] Keep the key map whole in `engine/keys.c`. Done when: each mode's keys and shortcuts round trip, with & | ^ ~ < > in Programmer. Cheaper substitute: digits only.
- [x] Commit: `engine: keypads of the approved design`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §1 | 556ef248f0d6a77adf31c7cf9f93bc4448c8e8b1
> **Review:** `docs/reviews/d01-t02-s1.json`

## 2. Several values in memory

> **Started:** 2026-12-17T02:49Z

Memory becomes a list, newest first. Standard and Scientific share it.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Corrected 2026-12-17:** Test all five commands in both modes against one list. Use the exact result after equals, the complete expression while editing and zero after clearing. Reject unfinished expressions and shown errors without substituting an earlier answer. Recall the selected exact value into a calculation. Preserve the list and calculator on allocation failure and the list on arithmetic failure. Check typed errors, retry and cleanup.

**Corrected 2026-12-17:** MS prepends and drops only the oldest at capacity. M+ and M- start from zero when empty. Compare every value, count, selected result and availability after each deterministic model step. Cover 99, 100 and 101 stores, duplicates, invalid indices, middle and oldest edits, removal to empty, clearing and disabled commands. Plant wrong-index, rounding, removal and availability faults independently.

**Build order:**

1. Write `engine/memory.c`. Done when: a random script equals a plain model.
2. Move Standard and Scientific to it. Done when: their tests still pass.

- [x] Store up to 100 values exactly in `engine/memory.c`. Done when: MS adds one, and M+ and M- act on the newest without rounding. Cheaper substitute: one value.
- [x] Recall, change, remove one and clear. Done when: each acts on the chosen entry and an empty memory disables MC and MR. Cheaper substitute: the newest only.
- [x] Refuse an error value. Done when: a shown error never reaches memory. Cheaper substitute: storing zero.
- [x] Commit: `engine: several values in memory`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §2 | f4a081fa832b8a66f22cd5d1ed704ca1f47fd988
> **Review:** `docs/reviews/d01-t02-s2.json`

## 3. History of a thousand

> **Started:** 2026-12-17T03:08Z

`engine/history.h` holds 50 entries and cannot lose one of them.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Corrected 2026-12-17:** Update the public history API and all three producers. Own the exact rational or word, mode, full expression, display and Programmer base, width and signedness. Exercise exact reuse of one third times three, changed Programmer settings and the longest Scientific expression. Bound storage and free it on eviction, removal, clearing, disabling and teardown. Prove that failed recording with a full ring leaves both calculation and list intact and permits retry.

**Corrected 2026-12-17:** Use capacity-relative checks across repeated wraps. Insertion touches one slot and leaves the others in place. Compare every entry to a plain model through interleaved additions and 1,000 removals including first, middle and oldest. Reject invalid removals unchanged. Confirm disable clears a full list and suppresses all producers until re-enabled empty. Plant independent faults for capacity, eviction, order, metadata, exact recall, removal and disabling.

**Build order:**

1. Extend `engine/history.c`. Done when: a thousand entries act as fifty.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Hold 1,000 entries with the mode they came from in `engine/history.c`. Done when: the 1,001st drops the oldest and adding stays as fast. Cheaper substitute: a larger array copied each time.
- [x] Remove one entry. Done when: 1,000 random removals equal a plain model. Cheaper substitute: clearing all.
- [x] Keep what is needed to use an entry again. Done when: its expression and its exact value both come back, and a programmer entry keeps its base. Cheaper substitute: the shown text.
- [x] Keep none when history is off. Done when: nothing is added, and turning it on again starts empty. Cheaper substitute: hiding them.
- [x] Commit: `engine: history of a thousand`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §3 | 2cfe8e4b590861c2324b30b7d51e5c9574afe109
> **Review:** `docs/reviews/d01-t02-s3.json`

## 4. Dates

> **Started:** 2026-12-17T03:27Z

The engine has no dates. It gets the two calculations of the design.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Corrected 2026-12-17:** Expose dates through the engine header, register dates.c in CMake and run the tests from im_main. Count Gregorian days independently across the supported range (3,067,670 days between endpoints). Check canonical years, then months, weeks and residual days in either order, including equal dates, month ends and leap days. Reconstruct from the earlier date over 100,000 pairs.

**Corrected 2026-12-17:** Check both directions and ordered clamping for individual and combined offsets, zero and 999. Reject impossible dates, fields outside 0 through 999, extreme integers and results outside either endpoint with an explicit status and intact previous output. Verify recovery and independent compiled arithmetic faults. Section 6 owns both dates, the calculation mode, Add or Subtract and three offsets in storage, including damaged field rejection. Section 22 owns restoration and recalculation.

**Build order:**

1. Write `engine/dates.c`. Done when: every day of 400 years is right.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Count the days between two dates from 1 January 1601 to 31 December 9999 in `engine/dates.c`. Done when: every day of 400 years agrees with a day by day count. Cheaper substitute: the system's functions.
- [x] Give the difference in years, months, weeks and days. Done when: adding it to the first date gives the second for 100,000 pairs, and 31 January to 1 March 2025 is 1 month and 1 day. Cheaper substitute: days divided by 30.
- [x] Add and subtract years, months and days. Done when: 31 January and a month is the last of February, and 29 February 2024 and a year and a month is 28 March 2025. Cheaper substitute: an overflow into March.
- [x] Refuse a date out of range. Done when: the table of limits passes and the last right value stays. Cheaper substitute: wrapping.
- [x] Commit: `engine: dates`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §4 | f4f18fc2fcc884ba63c0526412d1790dd7d52ab3
> **Review:** `docs/reviews/d01-t02-s4.json`

## 5. Converter results

> **Started:** 2026-12-17T03:38Z

The units are there. This decides how results are rounded and which others are shown.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Corrected 2026-12-17:** Register the Converter API, production source and executable tests. Keep the engine number for copying and further calculations. Match the approved page with half-up display rounding to ten significant digits (five below 0.001 in magnitude), trimming trailing zeros within the fifteen-digit ceiling. Test both signs, ties, carry, tiny numbers and recurring results. Choose up to three other units in order at absolute values from 0.01 inclusive to 1,000,000 exclusive. Show four significant digits below 100 and whole numbers otherwise. Cover all counts, boundaries, negative and zero inputs and stale results.

**Corrected 2026-12-17:** Start every category at units zero and one. Support editing either side, keep the last input authoritative and move it with its unit when swapping. Test both sides after each swap, offsets, edits and switching categories. Reject bad selections atomically, clear invalid results on conversion errors, skip out-of-range supplementary values and preserve state on allocation failure. Validate all twelve pairs during restoration. Verify all 101 labels against the approved table without changing the conversion identifiers. Plant independent faults for each behaviour.

**Build order:**

1. Write `engine/convert.c`. Done when: the Converter state's numbers come out.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Round a result to what the input can bear, at most 15 digits, in `engine/convert.c`. Done when: 0 degrees Celsius is 32 Fahrenheit and not 31.999, and 26.2 miles is 42.1648128 kilometres. Cheaper substitute: binary floating point.
- [x] Choose three more units of a handy size. Done when: the first three between 0.01 and a million that are not the two shown, in the table's order. Cheaper substitute: all.
- [x] Remember the two units of each of the 12 categories. Done when: each comes back with its own pair. Cheaper substitute: the first two.
- [x] Put the proper signs on units, such as m² and µm. Done when: each of the 101 units has its name and sign in the contract's form. Cheaper substitute: m2.
- [x] Swap the two. Done when: value and units change places and back again without loss. Cheaper substitute: typing again.
- [x] Commit: `engine: converter results`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §5 | e2e55153eb1d986d43368389a2b05f6d6582b875
> **Review:** `docs/reviews/d01-t02-s5.json`

## 6. Everything that is kept

> **Started:** 2026-12-17T04:10Z

**Corrected 2026-12-17:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-17T04:10Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s6-chain1.md`.

One format for mode, values, history, memory and settings.

**Phase:** 1
**Needs:** sdk-storage
**Surface:** no
**Threat model:** the file can be missing, cut short, damaged, read-only or written by a newer version; two copies of the program can run; the program can be killed during a write. Denial, sharing violations, allocation failure, short writes, exhausted storage and failed flush or replacement can occur at any step.

**Corrected 2026-12-17:** Use a bounded little-endian versioned envelope with checksum and length-delimited fields. Validate framing before decoding, then every count, tag, string, enum, date, unit and numeric bound. Decode into an independent object and publish only on success. Test valid-checksum damage, each prefix and 100,000 random files as well as allocation failure. Preserve multiple unknown compatible fields byte-for-byte through edits. Reject incompatible versions without quarantine or write.

**Corrected 2026-12-17:** Include Standard entry, pending and repeated operations, Scientific expression, byte caret and answer, Programmer word, base, width, carry, signedness and view, Converter category, authoritative side and exact input. Continue calculations after decoding. Exercise wrapped history, Scientific replay, Programmer words, full memory, history disable and re-enable, grouping, theme and angle. Test both directions for settings and exact rational values including fractions.

**Corrected 2026-12-17:** Use the SDK for the current user's local Calculator folder, independent of working directory. Prove isolated user roots and first creation. Serialise version check, quarantine and replacement across processes with crash release. Protect valid replacements and earlier damaged copies. Report recovered damage once and distinguish missing, inaccessible, incompatible, unsavable and memory failures. Keep the last good bytes through access, short write, flush and replacement failures, and test retry. SDK request 1797480648103685-307e5f covers missing shared services.

**Corrected 2026-12-17:** Exercise actual file replacement, including first save and full read-back, concurrent writers in both close orders and termination of either. Compare against independently saved whole snapshots at 200 random interruptions and deterministic boundaries around temporary creation, writing, flushing and replacement. Prove progress and that the final close wins even after another writer's later edit. Plant faults independently. Section 22 owns the visible recovery and failure notices and invokes the file service after edits and at final close.

**Corrected 2026-12-17:** Include Programmer accumulator, both operations, last operand, entry flags and error. Exercise partial input and repeated Equals. Preserve Scientific finished and error state and test fresh digits, continuation operators and recovery. Validate the editable Converter decimal against its exact input, including trailing points, zeros and negative zero. Resume typing and Backspace on both sides. Conversion overflow with a valid input is a restorable state.

**Corrected 2026-12-17:** A valid snapshot must load. Each prefix, checksum failure or invalid known field is damaged. Unsupported versions, failed allocation and failed reads are distinct refusals. Leave the destination untouched on every refusal. Forbid saves after a failed initial read until a successful explicit reload resolves it. Test edit, retry and close without altering the unread original. Before binding the dependent file service adopt the SDK user folder, process coordination and distinct allocation status in a separate pin commit with green build.yml and local build.

**Requested-by:** impossible/apps 1797580671486328-826e3f

**Resolved 2026-12-18:** SDK D07 T01 §23 provides the per-user folder, transaction guard, distinct read allocation status and test-only file faults requested in 1797480648103685-307e5f and 1797480793963444-5b5fc8. Calculator adopted its green implementation 702bdfc in 23300e4.

**Resolved 2026-12-18:** SDK request 1797581979587338-33e9b1 landed in 8f2a47d, adopted in 200e5e1 for 1797620275702021-714ccf. Test both allocation failures during quarantine with the original untouched. At each SDK boundary after creation, writing, flushing and publication, prove lock ownership, terminate the writer and check the file and cleanup on restart for both first use and replacement. Include a partial disk-full write and retry alongside the other eight faults and the 200 random interruptions.


**Build order:**

1. Write `engine/store.c`. Done when: every broken file is survived.
2. Write `src/store_file.c`. Done when: a kill leaves the old or the new file.

- [x] Write the format with a version and a checksum in `engine/store.c`. Done when: mode, current value, history, memory, all twelve validated Converter pairs including swaps, angle, settings including System, Light or Dark preference, both dates, date calculation mode, Add or Subtract and three offsets read back equal. Reject damaged dates and offsets. Cheaper substitute: plain text with no check.
- [x] Read any bytes in `engine/store.c`. Done when: every truncated prefix and 100,000 random non-snapshots are rejected without a crash or partial publication. Cheaper substitute: trusting the file.
- [x] Keep what a newer version wrote and this one does not know. Done when: an unknown field is still there after a save. Cheaper substitute: dropping it.
- [x] Replace the file in one step in `src/store_file.c`. Done when: killing the program at 200 random moments leaves the old or the new file. Cheaper substitute: writing in place.
- [x] Set a damaged file aside as `.damaged` and say so once. Done when: the program starts clean and the old bytes are kept. Cheaper substitute: deleting it.
- [x] Let two copies of the program share the file. Done when: the last one closed wins whole, and no mixture is ever read. Cheaper substitute: a lock that stops the second.
- [x] Commit: `engine: everything that is kept`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-18 | §6 | 7b16003a7aeec7c25336eff85274b3446ddeb2f1
> **Review:** `docs/reviews/d01-t02-s6.json`

## 7. Native frames and layouts against the design

> **Started:** 2026-12-17T02:07Z

The design is in `design/`. This is the tool that will judge the built program. The program's own side, the start that shows one state, comes with its window.

**Phase:** 0
**Needs:** none
**Surface:** no
**Threat model:** Frames come from a trusted local program in WSL driving Windows. Other Chromium versions, invalid state names, wrong dimensions, mismatched layouts, stale or partial output, file locks, interrupted writes, failed launches and orphaned child processes can invalidate evidence. Use a fresh scratch directory per run, a separate empty folder per invocation, no linked inputs, no overwrites, bounded reads and a nonzero result on failure. Preserve the approved references.

**Corrected 2026-12-17:** Use `IMPOSSIBLE_BUILD` or the default local build, with an explicit program override for tests. Normalize state names with the design checker and default to every state. Reject unknown or duplicate states. Each invocation receives a state slug, dark or light theme and a Windows-readable output path. It writes only `<state>-<theme>.png` and `layout.json` keyed by that slug in the format accepted by the approved checker. Require exact full image and layout sizes even for partial comparisons. Require identical geometry and properties across themes except ink and fill, joined as dark and light pairs as in the checker. Accept already paired colours only when both captures agree. Pass both restriction switches through unchanged. Retain diagnostic paths by state including mismatches in size or layout. Prove fresh retry, nonzero exit, malformed or missing files, hung child cleanup and unchanged references. Retire old capture names from executable code, tests and active usage instructions while preserving historical reviews and withdrawn contracts. Keep the ordinary launch smoke test. The native producer belongs to §9.

**Corrected 2026-12-17:** Check the program digest before and after every capture and at comparison completion. Reject an exchanged executable, incorrect layout sizes before cropping and incomplete PNGs including missing IEND. Verify the exact launches and empty destinations for default and selected states, normalized names, duplicate and unknown rejection, and faults inside and outside both restrictions. Verify linked files, collisions, oversized and interrupted output, sharing errors, launch failure and successful fresh retry with prior files intact. Read diagnostics back and check the planted pixel, size and layout errors. Exercise a Windows process tree through WSL with a Windows job, including timeout, interruption and a parent exiting early. Prove both parent and child are gone. Use the Windows Python interpreter for the job owner and document discovery.

**Build order:**

1. Write `tools/check_native.py`. Done when: it refuses a wrong frame.
2. Run the design's own check. Done when: every state matches.

- [x] Run `python3 design/check_design.py` and `--symbols` from a clean checkout. Done when: all 30 frames and their layouts match and every symbol is the SDK's. Cheaper substitute: one screenshot.
- [x] Write `tools/check_native.py <state...>`, which runs the program once for each state and theme with `--design-state <state> --theme <theme> --out <folder>`, joins what it wrote and calls `design/check_design.py --candidate`, with `--below-title` and `--within` passed on. Done when: a stand-in program that copies the design's own frames and layout passes. Cheaper substitute: comparing with its own last frame.
- [x] Stop a run that hangs, with its children, after 30 seconds. Done when: a stand-in that sleeps is reported by state and leaves no process. Cheaper substitute: waiting.
- [x] Refuse what is missing or wrong. Done when: a missing state, a wrong size, an element moved by a pixel, an erased text and a colour three steps off each fail by name in `tests/test_check_native.py`. Cheaper substitute: a score.
- [x] Write the difference picture of a failed state to the scratch folder. Done when: its path is in the output. Cheaper substitute: a plain no.
- [x] Remove `tools/check_frames.py`, `tests/test_frames.py` and the old start `--capture-standard`, which compare with frames that are gone. Done when: no executable, active test or current usage instruction names them (excluding this retirement item and history), and what they proved about planted differences is proved by `tests/test_check_native.py`. Cheaper substitute: keeping both.
- [x] Commit: `tools: native frames and layouts against the design`

**Test checkpoint:** `python3 design/check_design.py` prints that all frames and layouts match, and `python3 -m unittest tests.test_check_native` passes.

> **Verified:** 2026-12-17 | §7 | e5ce4e0131c5843d68482982c599bf5204c66828
> **Review:** `docs/reviews/d01-t02-s7.json`

## 8. Selenium UI and the colours of the contract

> **Started:** 2026-12-17T03:52Z

One typeface and one table of colours. Lato and Liberation Sans, which `src/faces.c` embeds, go.

**Phase:** 2
**Needs:** display-session, sdk-activation
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Colours" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** read every word and number at a glance.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Corrected 2026-12-17:** Measure the actual Selenium UI faces at every distinct character, size and weight in the layout against Chromium canvas advances from the approved page. Verify native ink, weight and coverage as well as the quarter-pixel limit. Selenium UI omits √, π, ˣ and ʸ. Use Impossible Fonts Argon Regular explicitly for those four mathematical marks and the SDK for font measurement, shaping and drawing. Its advances match the browser. Reject missing glyphs. General font fallback belongs to the SDK. Replace the old faces and notices in the shipped assets, code and README, keeping historical records. Compare the same release build against 3,607,552 bytes at fd5a37f.

**Corrected 2026-12-17:** Link colours and surface into Calculator and its window tests. Check the independent contract values, alpha, stops, named resources and rendered keys including contrast and the primary action. Exercise the production event and paint paths. Request SDK Mica and verify twenty pixels per theme and state against the 160 degree gradient, premultiplied at 80 percent only with an accepted backdrop and transparency enabled. Test refusal and disabled transparency at full opacity, inactive solid base and restoration after activation. Use the SDK for native activation state. The capture producer and header replacement remain in §9.

**Corrected 2026-12-17:** Default to System. Explicit Light and Dark survive system changes. Contrast temporarily overrides all three and restores the preference on exit. Refresh accent resources on each change without replacing the approved cyan and orange. Prove the next frame changes without losing input, calculation or history. Plant faults in palette, coverage, rendering and input retention. Preference storage belongs to §6 and Settings read-back to §20.

**Requested-by:** impossible/apps 1797546137015903-0f76e8

**Resolved 2026-12-18:** SDK request 1797479510061984-90ae35 shipped as D07 T01 §22. Use the activation API at green 553ec37 (Build 50146572696). Its implementation matches 302ea74, whose own build was cancelled. Check first paint, focus loss, owned popup, minimize and restore, and both themes with and without Mica.

**Build order:**

1. Embed the faces. Done when: each weight measures as in the design.
2. Write the colour table. Done when: no other file names a colour.

- [x] Embed Selenium UI Light, Regular, Semibold and Bold from Impossible Fonts with its licence in `assets/fonts/`. Done when: the advance of every character in `design/layout.json` is within a quarter pixel of the page's. Cheaper substitute: a system font.
- [x] Write the colours and gradients of `design/SPEC.md` "Colours" for dark, light and contrast in `src/colours.c`. Done when: a test finds no colour value in any other file of `src/`. Cheaper substitute: a colour where it is used.
- [x] Draw the window's surface over Mica, and whole when transparency is off or the window is inactive, in `src/surface.c`. Done when: both forms equal the contract's fill at 20 points. Cheaper substitute: a flat grey.
- [x] Follow the system's theme, contrast and accent while running in `src/colours.c`. Done when: each change is in the next frame and nothing typed or played is lost. Cheaper substitute: a restart.
- [x] Remove Lato, Liberation Sans and their notices from `assets/fonts/` and `src/faces.c`. Done when: no shipped file or active README names them and the program is smaller. Cheaper substitute: leaving them.
- [x] Commit: `window: typeface, colours and surface`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-18 | §8 | 4a345d5abe1f6f12d0686d3522d46fbd9c78f618
> **Review:** `docs/reviews/d01-t02-s8.json`

## 9. Window, first row and pages

> **Started:** 2026-12-17T22:54Z

**Corrected 2026-12-18:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-17T22:54Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s9-chain1.md`.

The window that `src/standard.c` opens draws its own header. It gets the frame all pages share.

**Phase:** 2
**Needs:** display-session, page-window
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** know the mode and change it.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. Capture arguments may be malformed, repeated or quoted. Output paths may be inaccessible or occupied, writes short or storage full. Allocation, numeric transfer and native resizing can fail mid-switch.

**Corrected 2026-12-18:** Build the shell, sizes, live first row and page routing here. Navigation content belongs to §14, History and memory to §15, Scientific controls to §16, Programmer to §17, Converter to §18, Date to §19, Settings to §20 and the small always-on-top mode to §21. Test button dispatch to those boundaries, including menu, Alt+H, angle and keep-on-top. Use SDK controls, Tab and arrow traversal, Enter and Space, pointer cancellation and visible keyboard focus. Remove the old theme button from painting, hit testing, activation and traversal. Prove unassigned former pixels are inert, overlap at y=34 and 35 belongs to History and system appearance still updates.

**Corrected 2026-12-18:** Route Alt+1 through Alt+4 in navigation order. Use the exact typed or current Standard operand and Scientific answer, never formatted text. Preserve pending Standard operations and unfinished Scientific input on return. Do not transfer errors or incomplete expressions. Failed numeric transfers or native resize must leave the original page and state intact. Test both directions by continuing calculation, including thirds and pending input. Keep unrelated pages independent. Cancel outgoing presses, repeats, capture, focus and held keys before switching. Deliver delayed releases to neither action. Check touch, pen, keyboard, focus loss, positive visible input and repaint, and 1,000 switches with allocation and window counts back at baseline after teardown.

**Corrected 2026-12-18:** Verify actual live client and minimum sizes in both directions, including the two Date heights. Use the SDK resize capability requested in 1797548056709367-630357. The small window has no first row. Register a capture-only Calculator target and Windows tests in CMake and the proof suite. Ordinary launches have no fixtures. Reject capture options in release and malformed, unknown, duplicate or incomplete options in capture. Use SDK argument parsing, a fresh output directory, exclusive writes, a valid PNG and layout.json only as a complete pair. Refuse locked or failed outputs. Check quoted paths and reproducible bytes at 96 DPI with greyscale text and fixed time, no motion or transparency, independently of normal interactive scaling at 100 and 150 percent.

**Corrected 2026-12-18:** Verify the complete ordered list of live first-row elements for each page in both themes against design/layout.json, including heading, symbols, absence of extras and converter category changes. Compare visible row components with the existing design thresholds below the title, including repeated symbol boxes by position within their owning buttons. Plant missing controls, wrong dimensions, theme and live layout faults. Whole-page comparisons follow in the sections that own the page bodies.

**Corrected 2026-12-18:** An unfinished destination wins over an incoming answer. In Standard preserve a pending operator with its operands. In Scientific preserve nonempty unfinished text. Otherwise transfer only between adjacent arithmetic pages, leaving both unchanged across unrelated pages, errors and unfinished Scientific sources. Test the next answer and expression. Suppress repeats and queued text from the outgoing held keys through release. Check fresh input and a single valid activation after pointer or Escape cancellation, including focus geometry, pointer modality, hover and press.

**Corrected 2026-12-18:** Before wiring live resizing, adopt the requested SDK API on a green SDK build in its own pin commit with app_build passing. Inject failed transfer, minimum and size operations. Verify original client, limits, focus, engines, page and retry. Compare live resource counts at warm-up and after complete cycles as well as teardown. Default tools/check_native.py to Calculator-capture.exe. Test Calculator.exe separately. Inject failures on either capture write, require cleanup of new files only, no output on invalid arguments and successful retry. Check Date's 16 px navigation symbol at both heights.

**Resolved 2026-12-18:** SDK 8f2a47d, adopted in 200e5e1, supplies live client sizing (D07 T01 §25) and the authored optical grid (D01 T02 §17). The window tests exercise rollback and 1,000 live switches. Run `python3 tools/check_desktop_dpi.py` with Windows Python, pywin32 and both 96 and 144 DPI displays to compare all 16 capture pairs.

**Resolved 2026-12-19:** SDK 2d5f92a, pinned in 9957b47, supplies D07 T01 §29. Calculator releases native capture on successful page switches. The private desktop test in tests/capture_switch.py observes real mouse capture before Alt+2 and its release on Scientific (Round 1 finding 6). Local Windows tests use the SDK private desktop launcher through tools/windows_capture.py.

**Requested-by:** impossible/apps 1797648625652391-7020fd

**Resolved 2026-12-19:** Calculator adopted SDK 01d3eb6 in 1f66358. The SDK publishes the PNG and layout together to a nonexistent local Windows directory under an existing parent. Pass that new directory as `--out`. The checker creates a fresh parent per invocation. The fault suite exercises both partial writes, interrupted staging cleanup in its own directory and a competing writer before rename (Round 1 finding 1). The native frame follows Calculator's theme. Only primary mouse clicks activate controls, with touch and pen handled separately.

**Resolved 2026-12-19:** Impossible SDK stamped D07 T01 §30 on main. Calculator adopted the verified implementation d81312a in 83a31d7 for request 1797663227620358-c1453c. Both partial writes and interrupted publication recover without leaving a partial pair, and a competing writer retains its output.

**Build order:**

1. Write `src/window.c`. Done when: each page has its size and first row.
2. Change pages 1,000 times. Done when: nothing leaks.

- [x] Open each page at its size by `design/SPEC.md` "Layout" in `src/window.c`. Done when: each size equals `design/layout.json`. Cheaper substitute: one size.
- [x] Draw the first row with menu, name and the page's own buttons. Done when: the row of the states Standard, Scientific and Converter passes. Cheaper substitute: the old picker.
- [x] Start in one state with `--design-state` and `--theme`, with the clock stopped, no motion and transparency off, and leave its frame and element list in `--out`. Done when: a release build refuses it, two runs give the same bytes, and name, box, text, type, radius, ink and fill come from the live element tree in the notation of `design/layout.json`. Cheaper substitute: a list written by hand.
- [x] Draw that window at 96 DPI whatever the scale of the desktop, with its client area from y = 32 until the title bar is hosted. Done when: a desktop at 150 percent gives the same frames. Cheaper substitute: refusing to run.
- [x] Remove the painted header and theme button from `src/paint.c`. Done when: nothing is drawn above the first row. Cheaper substitute: covering it.
- [x] Hand keys, focus and repaints to the page that is shown. Done when: a key never reaches a hidden page. Cheaper substitute: one large switch.
- [x] Keep the value when the page changes between Standard and Scientific. Done when: a test of both pages' engines passes it through, and other pages keep their own. Cheaper substitute: zero.
- [x] Commit: `window: first row and pages`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-19 | §9 | 7c70dbeb3dd7f92091c96032db9f5736ad5e0b4f
> **Review:** `docs/reviews/d01-t02-s9.json`

## 10. Windows 11 title bar

> **Started:** 2026-12-21T09:17Z

**Requested-by:** impossible/apps 1797846268498862-19014c

**Resolved 2026-12-21:** Calculator 17da07f adopted SDK 87808d7 (Build 50787369211), including the D05 T01 §27 stamp 2e4c619, for requests 1797844639959060-78dd2c and 1797859800324752-c28f00. Calculator f8a4925 then adopted SDK 0dc2be4 (Build 50790921161) for 1797860297792823-a98f23. The caption icon now opens the native system menu on the private desktop. The pinned caption probe and all 30 tests passed.

**Corrected 2026-12-21:** Calculator 7461c60 adopted SDK 99e09c4 (request 1797842831588055-5562b4). The API is present there. The pinned caption probe additionally requires the §27 stamp from 2e4c619 on a green SDK commit.

The SDK's title bar, with the program's icon and name, and nothing drawn in its place.

**Phase:** 2
**Needs:** display-session, caption, restore

**Resolved 2026-12-22:** Calculator 7e72d5a pins SDK 9cd7ce7 (Build 50897386042, request 1797891521439127-cd5658), which contains the restore repair 525d157. Both walks return to the exact outer rectangle and now run in the regular suite as `test_native_window_walk`.

**Parked 2026-12-21:** Impossible SDK owns native frame sizing. SDK 99e09c4 grows the restored rectangle by 11 px in height after maximise at minimum size and 155 px in width after minimise at user size on the 144 DPI private desktop. Request 1797845163806663-0f8da3 covers both cases in SDK `src/window.c` WM_GETMINMAXINFO. Resume with a green pin containing the restore repair and verify both placements with `python3 tools/check_caption_restore.py`. Keep the review record and the one design check.
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Window" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** know the window, move it and close it.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. Use WSL Python 3 and Windows Python on the SDK private desktop. Preserve exclusive capture publication, refusal of links and occupied paths and cleanup on failure.

**Input proof:** Exercise the native caption on the private desktop including minimum size, DPI transitions, hit boundaries, icon, drag, double-click, system menu, button and snap routing, activation and non-caption input. Verify setup failure and recovery without publishing a false successful frame. Retain the existing first-row and page tests.

**Corrected 2026-12-21 after plan review:** In `tests/capture_switch.py` verify hit tests and resulting placement, minimise, maximise, restore, system menu by keyboard and dismissal, drag and double-click, close and clean process exit. Exercise mouse, touch and pen input including cancellation without changing the calculation. Windows owns the native buttons and snap chooser.

**Capture proof:** Standard and Inactive window are complete designs. Compare both in both themes, including the real title, icon and surface. Verify the title and first row independently on ordinary partial pages. Keep on top has neither. Verify its 32 px compact caption, icon, drag and native reservations without the title or first row. Their bodies and the small-window return button belong to §§16 through 21. Do not change the approved frames or thresholds.

**Build order:**

1. Adopt the SDK commit that meets the Need. Done when: the build passes on it.
2. Host the title bar. Done when: the window behaves as any other.

- [x] Per `tools/sdk_needs.json`, build with an SDK that has the Windows 11 title bar, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned caption` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Per Window in `design/SPEC.md`, host the title bar with the icon from `identity/` and the title Calculator in `src/window.c`. Done when: icon, title and the first row of the page are where `design/layout.json` has them. Cheaper substitute: a painted strip.
- [x] In `src/window.c` per Window, leave minimise, maximise, restore, close, snap choices, system menu and drag to the host. Done when: the walk over each passes by pointer, touch and keyboard. Cheaper substitute: a button of our own.
- [x] In `src/paint.c` per Window, show the inactive window as the contract does. Done when: an inactive window has the plain surface and the paler title. Cheaper substitute: one look.
- [x] In `src/capture.c` per Window, add `inactive-window` with the Standard example. Done when: its own output names and inactive appearance pass in both themes and reactivation restores the title and icon. Cheaper substitute: a renamed active frame.
- [x] In `src/capture.c` per Acceptance, serialize the live surface and title before the first row. Done when: bounds, type, ink, full 160 degree gradient with middle stop or plain fill match and missing, displaced or restyled titles fail. Cheaper substitute: reference metadata.
- [x] In `tests/test_window.py` per Acceptance, compare the states that are built with the title bar in them. Done when: `python3 tools/check_native.py Standard inactive-window` passes without `--below-title`. Cheaper substitute: the rest of the window.
- [x] Commit: `window: the Windows 11 title bar`

**Restore checkpoint:** `python3 tools/check_caption_restore.py` must exit 0 for both placements before completion. This separate live Windows check runs the extended walk from `tests/capture_switch.py` and requires the exact original outer rectangle after each restore.

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-23 | §10 | 19a5e27699f5a8c6697bcc579dbab3de37e90bb6
> **Review:** `docs/reviews/d01-t02-s10.json`

## 11. Standard

> **Started:** 2026-12-19T18:35Z

**Corrected 2026-12-19:** Only Backspace repeats today. Extend its scheduling and cancellation to digits. The historical Current state predates the Selenium faces, SDK first row and Backspace symbol. Keep these. The approved Standard example in `src/capture.c` must exercise the real calculator, while ordinary startup stays empty.

**Requested-by:** impossible/apps 1797516880405580-d92104

**Requested-by:** impossible/apps 1797551870748332-826b1e

Calculator 03c929f adopted SDK 553ec37, a green descendant of 696ea41 with shared tracking and OpenType substitution. The subsequent pin b6179ec also supplies SDK D01 T02 §11 for glyph positioning.

**Updated 2026-12-18:** Impossible Fonts v2.013 at 93c45a00 supplies Selenium UI 1.103 for request 1797517405780447-4259c6. The native readouts use explicit `tnum` and the result uses `im_text_style.letter_spacing`. Keep the ten-digit checks in Semibold at 43 px and Light at 40 px, the unchanged default advances and the rendered alignment test. Compare the finished Standard page against the approved references without changing their limits.

**Phase:** 2
**Needs:** display-session, text, region

**Resumed 2026-12-20:** Calculator 517bf49 adopted SDK 5a8610a for Windows regional settings and live changes (1797705576117847-b4e369, SDK D07 T01 §40 stamped at 9fadfa3). Captures retain the fixed locale. Navigation, history, keep on top and exact clipboard transfers are in §§14, 15, 21 and 13 respectively.
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** calculate without thinking about the program.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. Keep Windows Python on the SDK private desktop and WSL on Python 3. Retain exclusive capture publication, refusal of linked or occupied paths and cleanup after failed writes.

**Corrected 2026-12-19 after plan review:** Use `engine/standard.c` to distinguish zero divided by zero from other division by zero. Verify exact errors including negative roots, overflow and refused memory writes, disabled controls and the following calculation. Exercise every Standard key, all keyboard shortcuts, replacement, repeated Equals, continuation, CE, pending recall and memory changes by pointer, touch and keyboard. Check empty and failed memory operations preserve state.

**Input proof:** Verify Tab in both directions, group arrows, single activation, disabled focus recovery, waiting ring through replacement and clearing, pressed and hovered pixels and Light outlines. Exercise every held digit including embedded zero, all devices, competing and late events, 449/450/524/525 ms, late ticks, refusal and bounded retry, deactivation and fresh input. Prove three real callbacks with changed digits. Measure the largest fitting type, clipping and intermediate positions through fractional scales and reset on edits.

**Capture proof:** Run the full suite alongside the checkpoint. Check all four calculations from `design/SPEC.md` line 155 and history order, trailing zero, release refusal and empty startup. Compare all live items in paint order below the title and retain the isolated row and symbol checks. Verify inaccessible output, short writes, disk exhaustion, interruption, existing output preservation, no partial pair and retry.

**Regional input:** Use the system decimal, grouping and digits for both lines with a true minus, matching keyboard input, multiple format tests and a fixed capture locale. SDK host request 1797705576117847-b4e369 covers Windows settings discovery.

**Build order:**

1. Update `src/paint.c`, `src/standard.c` and `src/capture.c` per `design/SPEC.md` Pages, Keypads and Acceptance. Done when: the state passes.
2. Walk it by keyboard. Done when: the walk passes.

- [x] Verify typography on the actual `sdk.json` pin, SDK 2fcc181 adopted in b6179ec (26 tests passed), per Type and symbols. Done when: `python3 tools/sdk_ready.py --pinned text` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Draw expression, result, memory row and keys in `src/paint.c` per `design/layout.json`. Done when: the state Standard passes in both themes. Cheaper substitute: the old measures.
- [x] Fit a long result in `src/paint.c` per Pages by whole pixels down to 15, then scroll with Home and End. Done when: exact fit, one pixel under it, trailing zeros and the longest result of the engine pass at 100 to 300 percent in both themes. Cheaper substitute: cutting it.
- [x] Set digits of one width with -1 px tracking in `src/paint.c` per Type and symbols from the face's own metrics. Done when: every digit of a result advances equally and no glyph is moved by hand. Cheaper substitute: shifting glyphs.
- [x] Mark the operator that waits for a number in `src/paint.c` with the Keypads 1.5 px cyan ring. Done when: it is marked until the next digit. Cheaper substitute: nothing.
- [x] In `src/standard.c` show each error in `engine/standard.c` in the engine's words and go on with the next key. Done when: division by zero, undefined and overflow each recover. Cheaper substitute: a message box.
- [x] In `src/standard.c` per Keypads act on release, not after leaving, and repeat held digits and Backspace. Done when: a Windows test receives three real timer callbacks, first at 450 ms and then each 75, and a timer that cannot be set is tried again. Retain cancellation on leaving, focus, key, page, scale and theme changes, with no catch-up burst or extra release action. Cheaper substitute: acting on press.
- [x] Consume SDK host regional settings in `src/standard.c` per `design/SPEC.md` line 113. Done when: decimal marks, native digits and grouping including user overrides update both readouts and decimal input on a Windows settings change, and the fixed captures still pass. Cheaper substitute: fixed comma grouping.
- [x] Commit: `calculator: standard`

**Test checkpoint:** `python3 tools/check_native.py "Standard" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

> **Verified:** 2026-12-20 | §11 | ca342a493a8c4c02429d60b1f66b08d78b95e26e
> **Review:** `docs/reviews/d01-t02-s11.json`

## 12. Backspace symbol

> **Started:** 2026-12-19T08:07Z

**Corrected 2026-12-19:** This replaces T01 §7. The current Standard key paints the word Backspace instead of the earlier private outline. Replace that text with the SDK's CalculatorBackspace symbol. The other keypad bodies belong to §§16, 17, 18 and 21. Screen reader integration follows in §23.

**Phase:** 2
**Needs:** display-session, sdk-backspace
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Type and symbols", "Acceptance" and the key rules at line 101, `design/frames/`, `design/layout.json`.
**Job:** take back the last digit, or hold to take back more.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. Windows tests run privately through Windows Python from WSL. Retain exclusive publication to fresh local destinations and refusal of occupied or linked output. Test out-of-order input, delayed timers, allocation failure and retry.

**Corrected 2026-12-19:** Prove pointer hold timing with a controlled clock and a real Windows callback. Require zero deletions before 450 ms, one per due callback at 450 ms and every 75 ms thereafter, no burst on delay, and safe cancellation on scheduling failure followed by successful retry. Physical Backspace deletes once per accepted key down, cancelling a pointer hold. Ignore duplicate text and stale repeats until release after interruption. Check Tab and keypad arrows, visible focus, Enter and Space once, continued navigation, deletion through zero, decimals, negatives, pending operands, evaluated results, error recovery and the next answer.

**Corrected 2026-12-19:** Check the key and its child symbol separately from the unchanged row in the same ordered capture. On injected icon failure require no published pair, existing output preserved, successful retry without fallback and a recoverable live repaint. Retain refused inaccessible outputs, short writes, disk exhaustion and interrupted publication cleanup with retry.

**Build order:**

1. Use the SDK's symbol in `src/paint.c`. Done when: no private glyph artwork or text fallback remains and the Light key outline stays intact.
2. Test its states. Done when: each passes.

- [x] Verify the green `sdk.json` pin in 83a31d7 supplies `CalculatorBackspace` from `design/calculator.html`. Done when: `python3 design/check_design.py --symbols --pinned` passes. Cheaper substitute: an unpinned copy.
- [x] Draw the Standard key in `src/paint.c` using the SDK icon control and authored 20 px grid from `design/layout.json`. Done when: the actual key and symbol crops pass the approved thresholds in both themes, with hover, press, focus, contrast, scaling and draw failure tested. Cheaper substitute: a copied outline.
- [x] Remove the text fallback and exclude private icon paths from `src/` per `design/SPEC.md` "Type and symbols". Done when: the source test rejects a private path and the glyph test rejects a missing or wrong symbol. Cheaper substitute: leaving the fallback.
- [x] Implement hold and cancellation in `src/standard.c` per `design/SPEC.md` line 101. Done when: mouse, pen and touch tap once on release or repeat after 450 ms every 75 ms, with no extra deletion on release. Leaving, cancellation, Escape, another key, lost focus, deactivation, page, theme or scale change stops repeat even on late ticks or releases. Test physical Backspace and fresh input after cancellation. Cheaper substitute: release only.
- [x] Name the live key Backspace in `src/capture.c` per `design/layout.json`. Done when: the ordered live list contains the named key and its symbol with correct bounds, radius, ink and fill, while all first-row comparisons still pass. Cheaper substitute: the sign.
- [x] Commit: `calculator: the SDK's backspace symbol`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-19 | §12 | e2b8f9acd13b2dcd91b6f28cc721f01e3e042f64
> **Review:** `docs/reviews/d01-t02-s12.json`

## 13. Copy and paste

> **Started:** 2026-12-21T18:40Z

Numbers go in and out in the system's own form. `engine/display.c` reads and writes it.

**Phase:** 2
**Needs:** display-session, menus, clipboard

**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** carry a number over.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files, arbitrary untrusted clipboard text.

**Corrected 2026-12-21:** Since §11, `src/standard.c` copies the grouped readout and parses a limited selection of separators. The grouped copy expectation in `tests/standard_tests.c` conflicts with `design/SPEC.md` under Pages. Write an ungrouped decimal for terminating values and a reduced numerator/denominator for recurring values so that even 1/3 survives unchanged. Use regional digits, decimal mark and minus. On paste prefer a valid regional number to a plain ASCII number when ambiguous. Scientific and Programmer gain their additional input grammars in §§16 and 17.

**Corrected 2026-12-21 after plan review:** Copy the active entry before equals and the exact current operand otherwise. Compare independent bytes and exact arithmetic for both, including pending operations, negative, localized, ambiguous and maximum size values and 1/3 times 3. Paste replaces an entry, continues pending work and recovers from errors. Check CE, next digit and repeated equals. Refusal including zero denominator must preserve the accumulator, entry, pending operation, repeat operand, expression and history. Verify continuation after refusal.

Only Standard offers numeric exchange today. Reject both operations without changing state in other shells. Test that isolation on every page. Add and test Scientific expressions in §16, Programmer base input in §17, Converter active side in §18 and Standard exchange in the small window in §21. Both date views and Settings decline numeric exchange.

Open Copy on secondary mouse or pen, touch hold, menu key or Shift+F10 at the result. Disable it on errors. Check keyboard navigation, Escape, outside dismissal, focus restoration and no release activation. Replace the expression with Copied for 900 ms, restart on repeated success and clear on input or failure. Compare native Standard in both themes and check menu bounds, feedback and focus at 100 and 300 percent and on appearance changes.

Bound synchronous SDK busy retries to the current action with no deferred paste across page, entry, focus or locale changes. Test both directions with a measured one second Windows holder and persistent contention, readback and recovery on an isolated clipboard. Verify preparation failure preserves prior content and report post-clear publication loss separately. Never test against the operator's clipboard. SDK request `1797878640076239-0ef456` owns isolated proof and distinguishing Windows publication failures.

**Build order:**

1. Write `src/clipboard.c`. Done when: every shown value pastes back equal.
2. Lock the clipboard. Done when: nothing is lost.

- [x] Build with an SDK that has flyouts and menus, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned menus` exits 0 and the build passes. Cheaper substitute: an unpinned copy. Verified on `287f33a` with all 30 tests passing.
- [x] Round trip the complete operand in `engine/display.c` per `design/SPEC.md` Pages. Done when: regional and plain numbers including long decimals and recurring ratios paste back equal. Cheaper substitute: rounding to the display limit.
- [x] Copy the result with Ctrl+C, a click on it and its SDK context menu in `src/clipboard.c` per §13 and `design/SPEC.md` Pages. Done when: all three paths write the same ungrouped exact value and the row says Copied, including keyboard and touch menu use. Cheaper substitute: the shown, rounded text.
- [x] Route Ctrl+V by page in `src/clipboard.c` per §13. Done when: Standard takes a number and every page that takes nothing leaves its value alone. Cheaper substitute: always changing Standard.
- [x] Refuse other text in `src/clipboard.c` per §13. Done when: malformed, oversized and incomplete text leaves the value unchanged and the reason is told. Cheaper substitute: reading the digits in it.
- [x] Retry clipboard contention in `src/clipboard.c` per §13. Done when: copy and paste survive a one second hold in `tests/standard_tests.c`, persistent contention ends with a visible failure, the value stays intact and the next attempt works. Cheaper substitute: silence.
- [x] Commit: `calculator: copy and paste`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-25 | §13 | aaa1f99b521229917ccd7c458586a338b0bd4052
> **Review:** `docs/reviews/d01-t02-s13.json`

## 14. Navigation pane

Windows' own pane with four calculators, twelve converters and the settings.

**Phase:** 2
**Needs:** display-session, nav
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Navigation" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** find the right calculator.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/navigation.c`. Done when: the state passes.
2. Walk it by keyboard. Done when: the walk passes.

- [ ] Build with an SDK that has the navigation view, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned nav` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [ ] Open the pane over the page from the menu button in `src/navigation.c`. Done when: the state Navigation passes in both themes. Cheaper substitute: a menu.
- [ ] Go to each of the 17 places. Done when: a test receives the name of each and it is marked when the pane opens again; its page is proved where it is built. Cheaper substitute: some.
- [ ] Close by Escape, a click beside it and a choice. Done when: the focus is on the page's first control, or back on the button. Cheaper substitute: staying open.
- [ ] Reach the pages by Alt+1 to Alt+4. Done when: a test receives the name of each from every page there is. Cheaper substitute: the pane only.
- [ ] Commit: `calculator: navigation pane`

**Test checkpoint:** `python3 tools/check_native.py "Navigation" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

## 15. History and memory pane

> **Started:** 2026-12-24T23:09Z

**Corrected 2026-12-25:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-24T23:05Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s15-chain1.md`.

Beside the keys where there is room, over them where there is not.

**Phase:** 2
**Needs:** display-session, scroll
**Surface:** yes
**Fidelity:** `design/SPEC.md` "History and memory" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** go back to a number.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; window placement, resize, and restoration refusal, monitor removal, and live work-area changes while opening or closing the pane; untrusted regional number formats, clipboard text and failures, and another program holding the clipboard or the files; up to 1,000 history and 100 memory entries virtualized within frame budgets.

**Corrected 2026-12-25:** Resolved all findings from `docs/reviews/01-calculator/D01-T02-s15-chain1.md` (Astra plan review on `0749b11`, 4 P1, 10 P2, 1 P3):

**Corrected 2026-12-25 (Placement, resize, and failures, Gaps 1, 3, 10):** Replace `"History unavailable"` in `src/standard.c` so `HISTORY` button activation and `Alt+H` toggle the live pane, show selected `cyan` ink on `HISTORY` when open, switch tabs, and restore focus through real window events independently of capture setup. Compute the docking threshold from the live effective client minimum width (`row.min_width + 240`, not nominal constants) at current DPI. On opening a narrower normal window, use `im_window_get_placement` and `im_window_set_placement` against `im_window_monitor` to grow right, else shift left inside the work area; on placement failure, monitor removal, or insufficient work area, roll back to prior placement and open the 62 percent bottom overlay (`flyhist`, top 8 px radius, `flyout` fill, `SurfaceStrokeColorFlyout` border, top shadow) without losing calculation state or leaving the window inaccessible. Track automatic width added by opening separately from subsequent user manual resize or maximize so closing only subtracts automatic growth when not manually resized or maximized. Test threshold boundaries (`min + 239` vs `min + 240`), leftward shift, maximized narrow and wide windows, failed placement and restoration, monitor removal, and manual resize crossing the threshold while preserving active tab and scroll offset.

**Corrected 2026-12-25 (Value reuse, Copy, mutation safety, and destructive postconditions, Gaps 4, 5, 6, 7, 8):** For `HISTORY_STANDARD` and `HISTORY_SCIENTIFIC` entries inject `entry->exact` via `std_paste`; for `HISTORY_PROGRAMMER` entries validate `history_word_valid(entry->word)` and convert signed (two's-complement width-masked `int64_t`) or unsigned (`uint64_t` up to `UINT64_MAX`) words to an exact `Num` (refusing invalid words without modifying state, leaving expression and word-specific page behavior to §16 and §17). For Memory entries use `memory_get` plus `std_paste` (not `std_recall`, which rejects `s->error`) so activating a saved memory entry recovers from division-by-zero and error states while preserving pending binary operations, repeated equals, and subsequent digit entry, and leaving calculator and lists intact on allocation failure; keep the `MR` button's disabled-on-error behavior unchanged. Add `calculator_copy_value(im_window *window, const Num *value)` in `src/clipboard.c` (using `display_exchange` plus regional formatting independent of `a->calc.entering`, `a->calc.error`, and `RESULT` enabled state; converting valid `HistoryWord` to exact `Num` first), with no real clipboard writes in capture. Bind every pending press, touch long-press gesture, and entry action to a monotonic list-mutation generation counter and cancel pending actions on history or memory insert, eviction, removal, clear, scroll, tab switch, focus loss, or pointer cancel before release; suppress duplicate activation after touch long-press opens Copy and Remove. Assert exact surviving entries and order on single-entry Remove (including removing one of equal-looking duplicate rows by index), inactive-list preservation (clearing Memory preserves History and vice versa), calculator preservation, last-item removal to empty state (`"There’s no history yet."` or `"There’s nothing saved in memory."`), disabled Clear all when empty, immediate `MC`/`MR` refresh, and repeated activation. Restart persistence read-back of removed and cleared lists stays covered by §22.

**Corrected 2026-12-25 (Keyboard, overlay hit testing, capture, virtualization, pages, and appearance, Gaps 2, 9, 11, 12, 13, 14, 15):** Support `Tab` and `Shift+Tab` traversal from keypad into pane tabs, Clear all, and entries; `Left` and `Right` across tabs and entry actions; `Up`, `Down`, `Home`, and `End` (including direct keyboard reach to the newest result) with automatic scroll-into-view; `Enter` and `Space` activation; `Delete` remove on the focused entry; deterministic post-removal focus (next entry, else previous, else active tab); `Escape` precedence (entry actions, then narrow overlay, then restore focus to `HISTORY`); hit targets at least 32 DIP high; and exclusive overlay hit testing so covered keys never fire while ordinary shortcuts (`Alt+H`, `Ctrl+C`, etc.) work. (Undo for accidental removal or clearing is not in `design/SPEC.md` and is left out as an unapproved visual addition per P3 #15.) Wire `history-pane`, `memory-pane`, and `narrow-history` in `src/capture.c` through the shared live rendering and layout emitter (never fixture-only pictures) driven by real calculations and memory stores with newest-first ordering, localized formatting, and retained display precision (`1,435.20`), verified against non-fixture values, grouping changes, and long wrapped entries. Virtualize row formatting, measurement, and painting in `src/side_pane.c` over `im_scroll_view` and `im_scroll_bar` (both required by `python3 tools/sdk_ready.py --pinned scroll`) to O(visible) per frame, measured against the display refresh interval (`im_window_monitor` / 16.67 ms at 60 Hz), with exact first and last visible rows, partial-row clipping, scroll clamping, 1,000-entry eviction, and scroll-offset correction after deletion across 100 to 300 percent scales. Verify shell-level `calculator_switch(w, SMALL_PAGE)` and non-History pages (`CONVERTER_PAGE`, `DATE_PAGE`, `SETTINGS_PAGE`) in `standard-tests` (preserving tab, scroll, focus, and requested visibility; ignoring `Alt+H`; rolling back on failed transition; reopening on return to `STANDARD_PAGE`); live keep-on-top button round-trip integration completes when §21 lands alongside §15. Test `history.disabled` (no new history recorded, independent Memory access, empty and disabled states, immediate refresh on re-enabling; confirmation dialog stays owned by §20) and live appearance changes while open (all four High Contrast themes, Light and Dark, and text scaling without clipped values or inaccessible actions, keeping active tab, selection, and scroll offset).

**Corrected 2026-12-25 (Plan review a423306 gaps 1 to 11):**
- Gap 1 (P1): Add `std_recall_value(Standard *s, const Num *operand)` in `engine/standard.h` and `engine/standard.c` for History and Memory entry reuse that sets `cur`, clears `error`, `entering`, `after_op`, and `operand_text`, preserves `pending` and `acc`, and preserves `last_op` and `last_operand` independently of ordinary `std_paste`, so repeated equals (for example `5 + 2 =`, recall `10`, press `=` gives `12`), subsequent digit entry, and error recovery all work for both lists.
- Gap 2 (P1): Increment the pane's monotonic mutation generation counter on in-place Memory updates (`M+`, `M−`, `Ctrl+P`, and `Ctrl+Q` via `memory_write`) in addition to insert, eviction, removal, and clear; test `Ctrl+P` and `Ctrl+Q` during pending actions.
- Gap 3 (P1): Cancel or revalidate any held or pending pane action (including Remove and Clear all) on pane closure (`Alt+H`, `HISTORY`, page switch), DPI or scale change, and crossing the docking threshold even when window focus is not lost; assert neither list changes on stale release.
- Gap 4 (P2): Retain per-entry decimal precision (`places`) alongside each `HistoryEntry` and `Memory` entry (`engine/history.h`, `engine/memory.h`, updated on store, in-place arithmetic, eviction, and removal, and persisted in `engine/store.c`), so `1,435.20` keeps its trailing zeros independently of `app->places` across subsequent calculations and restarts; test equal numeric values with different displayed precision.
- Gap 5 (P2): Add live hover, keyboard focus, and touch long-press discovery tests for Copy and Remove on both lists (including wrapped long values), asserting action visibility, focus indication, dismissal, at least 32 DIP target height, and unobscured values.
- Gap 6 (P2): Exercise real pointer and touch scrolling event sequences (mouse wheel, scrollbar thumb drag, scrollbar track click, and touch drag with drag cancellation without row activation) plus full 100-entry Memory boundary, scrolling, and eviction coverage alongside 1,000 History entries.
- Gap 7 (P2): Assert exact before-and-after placement rectangles after automatic leftward growth and closure, recovery after refused restoration, and live work-area contraction and expansion (such as taskbar moves without monitor removal) with preserved calculation state.
- Gap 8 (P2): Record the initiating focus control when opening the pane (`Alt+H` from a keypad control remembers that control; clicking `HISTORY` remembers `HISTORY`), restore focus to the initiating control on Escape or close when still valid and enabled (falling back to `HISTORY` otherwise), and consume Escape on dismissal without clearing the calculation.
- Gap 9 (P2): §22 explicitly verifies restart read-back after single-entry duplicate removal and single-list clear (exact surviving entries, order, per-entry decimal precision, inactive-list preservation, empty-list restoration, and failed-save retry).
- Gap 10 (P2): Require verified green GitHub Actions `build.yml` CI evidence for the exact pinned SDK SHA alongside `python3 tools/sdk_ready.py --pinned scroll`.
- Gap 11 (P3): Add keyboard-accessible `Ctrl+Z` undo while the pane is open for the most recent single-entry Remove or Clear all, restoring exact entries, order, per-entry precision, focus, and scroll position without adding unapproved visible chrome (any visible Undo UI requires operator design approval); test undo after duplicate removal and full-list clearing.

**Build order:**

1. Pin a green SDK commit carrying both `D05 T01 §2` (`ScrollView`) and `D05 T01 §31` (`ScrollBar`). Done when: `python3 tools/sdk_ready.py --pinned scroll` exits 0.
2. Add `calculator_copy_value` in `src/clipboard.c`, write `src/side_pane.c`, wire live `HISTORY`/`Alt+H` in `src/standard.c`, placement/resize in `src/window.c`, and live capture routes in `src/capture.c`. Done when: `History pane`, `Memory pane`, and `Narrow history` pass `check_native.py` and `standard-tests` passes every behavioral, failure, and performance check.

- [x] Build with a green SDK commit that includes both `D05 T01 §2` (`ScrollView`) and `D05 T01 §31` (`ScrollBar`) in `sdk.json`. Done when: `python3 tools/sdk_ready.py --pinned scroll` exits 0, GitHub Actions `build.yml` succeeded on that exact SDK SHA, and `app_build.py` passes with integrated SDK scrollbars. Cheaper substitute: keeping the current pin with `im_scroll_view` only, drawing custom scrollbars, or accepting an unverified CI commit. Source: `tools/sdk_needs.json` `scroll`, `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 2, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 10.
- [x] Wire live `HISTORY` button activation and `Alt+H` toggling in `src/standard.c` (replacing `"History unavailable"`) with selected `cyan` ink when open, tab switching, repeated toggling, and focus restoration to the initiating control when valid and enabled (else `HISTORY`). Done when: `standard-tests` exercises real window events independently of capture setup for open, close, tab switch, repeated toggle, and focus restoration from both `HISTORY` and keypad controls. Cheaper substitute: capture-only pane visibility or always forcing focus to `HISTORY`. Source: `src/standard.c`, `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 3, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 8.
- [x] Implement the 240 DIP docked pane in `src/side_pane.c` and effective-minimum placement in `src/window.c` using `row.min_width + 240`, `im_window_get_placement`, `im_window_set_placement`, and `im_window_monitor`, tracking automatic growth separately from user resize and maximize, with rollback to overlay on failure or monitor removal. Done when: `History pane` and `Memory pane` pass `check_native.py` in both themes and `standard-tests` proves `min + 239` vs `min + 240` boundaries, exact before-and-after placement rectangles on automatic leftward growth and close, maximized narrow and wide windows, failed placement and restoration recovery, monitor removal, live work-area contraction and expansion, and manual resize preservation without moving keys. Cheaper substitute: nominal width constants, always widening off-screen, or undoing manual resizes. Source: `design/SPEC.md` "History and memory", `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gaps 1, 10, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 7.
- [x] Implement the 62 percent bottom overlay (`flyhist`) in `src/side_pane.c` with exclusive hit testing when the work area cannot hold `row.min_width + 240` or the user resizes below it, keeping active tab and scroll offset across transitions. Done when: `Narrow history` passes `check_native.py` in both themes, covered keypad keys never fire on overlay taps, and manual resize across the threshold preserves tab and scroll state. Cheaper substitute: letting clicks pass through to covered keys or closing the pane on resize. Source: `design/SPEC.md` "History and memory", `design/layout.json` `narrow-history`, and `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gaps 9, 10.
- [x] Add `std_recall_value(Standard *s, const Num *operand)` in `engine/standard.h` and `engine/standard.c` and wire exact entry reuse in `src/side_pane.c` for `HISTORY_STANDARD`/`HISTORY_SCIENTIFIC` (`entry->exact`), validated `HistoryWord` signed/unsigned conversion (`history_word_valid`) for `HISTORY_PROGRAMMER`, and `memory_get` for Memory, preserving `last_op`/`last_operand` and pending binary operations while clearing errors and leaving state intact on allocation failure. Done when: `standard-tests` proves repeated equals after recall (`5 + 2 =`, recall `10`, `=` gives `12`), exact fractions beyond 32 digits, negative and `UINT64_MAX` Programmer words, invalid-word refusal, Memory error recovery, `MR` remaining disabled on error, subsequent digit entry, and intact state on allocation failure. Cheaper substitute: using `std_paste` (clears `last_op`), `std_recall` (fails on error), assuming every history entry carries `Num`, or pasting rounded display text. Source: `engine/history.h`, `engine/standard.c`, `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gaps 4, 5, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 1.
- [x] Retain per-entry decimal precision (`places`) in `engine/history.h`, `engine/memory.h`, and `engine/store.c` across insertion, in-place arithmetic, eviction, removal, and restart persistence, rendered in `src/side_pane.c`. Done when: `standard-tests` and `store-tests` prove `1,435.20` keeps its trailing zeros independently of `app->places` across subsequent unrelated calculations, equal numeric values with different precision remain distinct in display, and precision survives save and reload. Cheaper substitute: formatting every row from global `app->places`. Source: `src/standard.c`, `engine/memory.h`, `engine/store.c`, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 4.
- [x] Add `calculator_copy_value(im_window *window, const Num *value)` in `src/clipboard.c` independent of `a->calc.entering`, `a->calc.error`, and `RESULT` enabled state (converting valid `HistoryWord` to exact `Num` first), formatting exact ungrouped regional or fraction text with no real clipboard writes in capture. Done when: `standard-tests` verifies exact clipboard bytes for distinct older rows copied while editing or during an error, exact fractions, regional digits, negative values, maximum-size operands, busy retries, permanent failure, visible feedback, and unchanged calculator state. Cheaper substitute: reusing `calculator_clipboard` on the current readout. Source: `src/clipboard.c` and `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 6.
- [x] Guard all pending pane presses, touch long-press gestures, and entry actions in `src/side_pane.c` with a monotonic list-mutation generation counter covering insert, in-place `M+`/`M−` (`Ctrl+P`/`Ctrl+Q`) replacement, eviction, removal, and clear, plus cancellation or revalidation on scroll, tab switch, focus loss, pointer cancel, pane closure (`Alt+H`, `HISTORY`, page switch), DPI or scale change, and docking-threshold crossing, suppressing duplicate activation after long press. Done when: `standard-tests` verifies every listed mutation and geometry or closure change between press and release cancels the pending action without modifying either list or double-activating. Cheaper substitute: holding raw row indices or omitting in-place `M+`/`M−` and non-focus-loss layout changes. Source: `engine/history.h`, `engine/memory.h`, `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 7, and `docs/reviews/01-calculator/D01-T02-s15.md` Gaps 2, 3.
- [x] Wire single-entry Remove (`history_remove`/`memory_remove`), Clear all, empty states (`"There’s no history yet."`, `"There’s nothing saved in memory."`), immediate `MC`/`MR` refresh, and keyboard-accessible `Ctrl+Z` undo for the most recent Remove or Clear all while open (no unapproved visible Undo chrome) in `src/side_pane.c` with live hover, focus, and touch long-press discovery of Copy and Remove (targets at least 32 DIP high). Done when: `standard-tests` asserts exact surviving entries and order for duplicate rows, inactive-list preservation, calculator preservation, last-item removal to empty state, disabled Clear all when empty, `MC`/`MR` refresh, `Ctrl+Z` undo restoring exact values, precision, order, focus, and scroll offset, and live hover/focus/long-press visibility and dismissal with unobscured wrapped values. Cheaper substitute: clear all only, asserting only empty-state text, or skipping live discovery tests. Source: `design/calculator.html`, `design/SPEC.md` "History and memory", `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 8, and `docs/reviews/01-calculator/D01-T02-s15.md` Gaps 5, 11.
- [x] Implement full keyboard navigation in `src/side_pane.c` and `src/standard.c`: `Tab`/`Shift+Tab`, `Left`/`Right` across tabs and entry actions, `Up`/`Down`/`Home`/`End` (newest-entry reach) with scroll-into-view, `Enter`/`Space` activation, `Delete` remove, post-removal focus, and `Escape` precedence (actions, overlay, restore initiating focus else `HISTORY`) consuming Escape without clearing the calculation. Done when: `standard-tests` walks every sequence including off-screen entries, removal of first/middle/last rows, opening via `Alt+H` from a keypad control and restoring it on Escape, and confirms ordinary shortcuts continue to work. Cheaper substitute: pointer-only actions, losing focus after removal, or clearing the sum on Escape dismissal. Source: `design/SPEC.md` "Keyboard, touch and screen reader", `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gaps 9, 15, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 8.
- [x] Wire `history-pane`, `memory-pane`, and `narrow-history` in `src/capture.c` through the shared live renderer and layout emitter driven by real calculations and memory stores with newest-first ordering, localized formatting, and retained per-entry display precision (`1,435.20`). Done when: `check_native.py` passes all three states in both themes and `standard-tests` verifies non-fixture values, grouping changes, and long wrapped entries render identically through the same path. Cheaper substitute: fixture-specific static rendering or dropping trailing decimal zeros. Source: `src/capture.c`, `design/layout.json`, and `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 12.
- [x] Virtualize row formatting, measurement, and painting in `src/side_pane.c` over `im_scroll_view` and `im_scroll_bar` to O(visible) per frame with partial-row clipping, scroll clamping, 1,000-entry History and 100-entry Memory eviction, offset correction after deletion, and real pointer/touch scroll events. Done when: `standard-tests` confirms O(visible) row builds and draws, real mouse wheel, scrollbar thumb drag, scrollbar track click, and touch drag (with drag cancellation without row activation), reachable first and last entries for both 1,000 History and 100 Memory entries, correct clipping and post-deletion offsets across 100 to 300 percent scales, and measured scroll frame timing within the display refresh interval (`im_window_monitor` / 16.67 ms at 60 Hz). Cheaper substitute: formatting all 1,000 rows, setting scroll offsets directly, or testing only History. Source: `../SDK/ui/controls/scroll_view.h`, `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gap 13, and `docs/reviews/01-calculator/D01-T02-s15.md` Gap 6.
- [x] Handle `SMALL_PAGE` (§21), non-History page switches (`CONVERTER_PAGE`, `DATE_PAGE`, `SETTINGS_PAGE`), `history.disabled`, and live appearance changes in `src/side_pane.c` and `src/window.c` (recording live keep-on-top round-trip completion with §21 and confirmation dialog with §20). Done when: `standard-tests` verifies shell-level hide/ignore `Alt+H`/failed transition rollback/reopen with saved tab, scroll, and focus, no new history while disabled with independent Memory access and immediate refresh on re-enable, and all four High Contrast themes plus text scaling without clipping or lost scroll offset. Cheaper substitute: leaving the pane closed on return or clipping under larger text. Source: `engine/history.c`, `design/SPEC.md` "Scale and contrast", and `docs/reviews/01-calculator/D01-T02-s15-chain1.md` Gaps 11, 14.
- [x] Commit: `calculator: history and memory`

**Test checkpoint:** `python3 tools/check_native.py "History pane" "Memory pane" "Narrow history" --below-title` exits 0 on frames and layouts of the built program in both themes (failing when one element is moved by a pixel), and `standard-tests` passes live toggle/tabs with initiating focus restoration, effective-minimum placement (leftward growth, refused restoration, live work-area resize), overlay exclusivity, `std_recall_value` repeated-equals and error recovery, per-entry decimal precision, `calculator_copy_value`, mutation/closure/geometry-cancelled pending actions (including `Ctrl+P`/`Ctrl+Q`), live hover/focus/long-press Copy/Remove discovery, duplicate/inactive-list destructive postconditions plus `Ctrl+Z` undo, full keyboard traversal (`Home`/`End`/post-removal focus/`Escape`), non-fixture live rendering, O(visible) 1,000-entry History and 100-entry Memory scrolling via wheel/thumb/track/touch, `SMALL_PAGE` shell transitions, `history.disabled`, and live contrast/text-scale changes.

> **Verified:** 2026-12-25 | §15 | 96b4aadeaaabf23d31c7da9172bbd000647b8f3f
> **Review:** `docs/reviews/d01-t02-s15.json`

## 16. Scientific

> **Started:** 2026-12-25T10:47Z

**Corrected 2026-12-25:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-25T08:56Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s16-chain1.md`.

A whole expression, as one writes it.

**Phase:** 2
**Needs:** display-session, text
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** write it down and have it worked out.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files; untrusted external clipboard text, embedded NULs, malformed UTF-8, deep nesting, oversized text, allocation failure, interrupted and failed persistence (preserving valid application state in §16 while §22 owns file recovery), and input or pointer capture cancellation.

**Corrected 2026-12-25:** SDK capability `text` is already ready (`python3 tools/sdk_ready.py --pinned text` exits 0 on pinned SDK `5e17f2fedfd8`).

**Corrected 2026-12-25 (Plan review bb86c5422b94a8b4 findings 1 to 13):**

- Caret-aware recall (#1): `sci_recall_at` and `sci_recall` preserve prefix and suffix when editing at any caret position (`0 <= caret <= length`), inserting exact wrapped operands (`(num)`, `(-num)`, `(num/den)`, `(-num/den)`) and refusing atomically with `CALC_OVERFLOW` when capacity is exceeded.
- Single evaluator (#2): `sci_equals` in `engine/expr.c` is the sole owner of bracket completion (remove duplicate `evaluate()` in `engine/keys.c:55-70`), committing closed `)` only on success, preserving original `s->text`, `s->ans`, and `s->history` on any error or `CALC_MEMORY`, and never setting `has_error_pos` on resource failures.
- Persistence compatibility (#3): reconcile `engine/store.c:193-218` with `CALC_UNFINISHED`, `CALC_UNDEFINED`, and `s->caret` (decoding into `s->caret` while keeping `Store.caret` compatible and validating `s->display` for all non-`CALC_MEMORY` errors); application restart read-back proof stays assigned to §22.
- Clipboard validation (#4): Scientific clipboard paste rejects empty, embedded-NUL, invalid UTF-8, control-char, oversized, and over-nested input atomically; parses single regional or plain numbers first (wrapping to preserve precedence), else validates Scientific expressions via `sci_paste_expression`, leaving calculation state untouched on refusal.
- Caret-aware deletion (#5): replace suffix-based `SCI_CE` and `SCI_ERASE` in `engine/keys.c:84-97` with `sci_ce_at` and `sci_erase_at` operating at `s->caret`, keeping `Delete` mapped to `CE` per `design/SPEC.md:119` with no conflicting forward-delete binding on plain `Delete`.
- Active-page traversal (#6): add `calculator_last_key(const Calculator *a)` so forward and reverse keyboard traversal in `src/standard.c` and `src/side_pane.c:1394-1399` uses each page's actual key count (`28` Standard, `19` Small, `46` Scientific) instead of assuming `RESULT - 1`.
- Function, transition, memory, angle, and error-recovery proofs (#7, #8, #9, #10, #12, #13): require expected results for every keypad key and keyboard route (`%` vs `mod`, `Ctrl+K` = `π`, `root(x,n)`, `cbrt`, `ans`, implicit multiplication); verify post-equals continuation vs fresh digit and `CALC_MEMORY`/history-add rollback; verify `MC`/`MR`/`MS`/`M+`/`M−` states, shortcuts, and error refusal; verify `DEG`/`RAD` trig and inverse-trig results, indicator consistency, and recall restoration (with Settings and restart read-back under §§20 and 22); require all 40 unfinished cases with exact `error_pos` and `caret` plus reachable mid-expression error correction in long expressions without clearing unaffected terms.

**Corrected 2026-12-25 (Engine contract):** Extend `Scientific` in `engine/expr.h` and `engine/expr.c` with UTF-8-safe byte `caret`, `error_pos`, and `has_error_pos`. Add `sci_set_caret`, `sci_move_caret`, `sci_ce_at`, `sci_erase_at`, `sci_try_insert_at`, `sci_insert_at`, `sci_backspace_at`, `sci_reopen`, `sci_diagnose_error`, `sci_paste_expression` (atomic validation refusing non-expression or oversized text while preserving state), `expr_validate`, and `expr_eval_at` (distinguishing `CALC_UNFINISHED` from `CALC_SYNTAX` and recording exact error byte offset). Keep `sci_insert` and `sci_backspace` as end-based wrappers while caret-based `*_at` routines edit at `s->caret`. Update `sci_equals` to auto-close unclosed `(` when valid and within `SCI_MAX_EXPRESSION`, committing the closed text on success, keeping `s->text` unchanged with `s->error_pos` and `s->caret` at the failure site on non-resource errors, and leaving all state unchanged (including `s->caret` and `has_error_pos`) on `CALC_MEMORY`. Note that `engine/func.c:558` (`num_root(x, n)`), `engine/expr.c:116`, and `tests/engine_tests.c` use `root(x, n)` (radicand first, degree second, e.g. `root(32,5)=2` and `root(27,3)=3`); keep the engine's documented argument order rather than silently inverting it for the `design/SPEC.md:120` example `root(3, 8)`.

**Corrected 2026-12-25 (UI, shell, clipboard, history, and capture):** Add `src/scientific.c` (registered in `CMakeLists.txt`), raise `RESULT` in `src/standard.h` from `29` to `47` (`body[RESULT + 3]`) for the 47-key `PAD_SCI` layout (5 memory + 42 scientific keys, Backspace icon at index 10), and wire `SCIENTIFIC_PAGE` in `src/standard.c`, `src/paint.c`, `src/clipboard.c`, `src/side_pane.c`, and `src/capture.c`. Render the `474 x 528` Scientific frame matching `design/SPEC.md` and `design/layout.json` (`DEG`/`RAD` in cyan `PAGE_ACTION` already coloured by `src/paint.c:159`, expression and editable caret readout shrinking 43 to 15 px with horizontal scroll keeping the caret visible, error message and error-position highlight without clearing text). Handle full pointer/touch/pen/keyboard input: click-to-place caret, `Left`/`Right`/`Home`/`End`, `Backspace`/`Delete`/`CE`/`Escape`, repeat on digits and Backspace, all keypad keys plus literal keyboard typing for every engine function including `cbrt`, `root`, and `ans`, and `DEG`/`RAD` switching preserving angle. In `src/clipboard.c`, copy exact `ans` when finished or `text` when editing; paste regional or plain numbers or validated expressions at the caret refusing invalid text without modifying state. In `src/side_pane.c`, dock at `row.min_width + 240` (`714` DIP) or fall back to the 62 percent narrow overlay; recall `HISTORY_SCIENTIFIC` expression, `previous`, and `angle` for mid-expression editing and re-evaluation, and recall `HISTORY_STANDARD`, `HISTORY_PROGRAMMER`, and `Memory` as exact operands. Wire `--design-state scientific` in `src/capture.c` through real calculations (`sin(30)+√(16)×2^3 =` and `32.5` in `DEG`).

**Corrected 2026-12-25 (Verification):** Pass `check_native.py "Scientific"` in both themes (failing on a 1 px element shift). Cover a table of 40 unfinished expressions (auto-closed and genuinely unfinished), mid-expression caret edits, recall+edit+re-evaluate, angle persistence, `root(x, n)` and every engine function, and atomic paste refusal in `tests/engine_tests.c`. Cover live UI caret hit-testing/keyboard, DEG/RAD switching, clipboard copy/paste refusal, History/Memory integration, scale, and contrast in `tests/standard_tests.c`. Complete binding Claude Opus Design Check on light/dark Scientific frames (including editing caret, error highlight, and `RAD` states).

**Corrected 2026-12-25 (Plan review 040dc3bbda283163 findings 1 to 14):**

- Grammar-only validation (#1): add `expr_validate(const char *text, size_t length, size_t *out_error_pos)` in `engine/expr.h` and `engine/expr.c` using a `syntax_only` parser pass that checks full grammar (numbers, function names, exact `argc`, parentheses, operators, implicit multiplication, trailing tokens, and `SCI_MAX_DEPTH`) without stopping on arithmetic errors (`CALC_DIV_ZERO`, `CALC_INVALID`, `CALC_UNDEFINED`, `CALC_OVERFLOW`). `sci_paste_expression` validates through `expr_validate` so `1/0+garbage`, `1/0+`, and over-nested suffixes are refused atomically while valid grammar like `1/0` is accepted.
- Operand vs whole-expression paste (#2): `sci_paste_expression` inserts verbatim when `s->finished || s->length == 0`, and wraps in `(...)` during mid-expression operand paste unless the pasted text is already a single balanced `(...)` group or a standalone primary function call `name(...)` (and not immediately preceded by an ASCII letter that would merge identifiers). Total byte length including protective parens is checked against `SCI_MAX_EXPRESSION` before mutating state.
- Unambiguous `%` vs `mod` exchange grammar (#3): move `%` to `parse_postfix` as postfix percent (`v / 100`, e.g. `50% = 0.5`, `200×50% = 100`) and keep `mod` in `parse_term` as binary remainder (`17 mod 5 = 2`), so typed, pasted, copied, and recalled calculations share one grammar and produce identical results.
- Atomic capacity refusal (#4): add `sci_try_insert_at` in `engine/expr.h` and `engine/expr.c` checking full required bytes (including `"ans"` and optional space when continuing a finished result) before clearing or mutating `Scientific`, returning `CALC_OVERFLOW` with zero truncation. `engine/keys.c` and `src/scientific.c` surface `"Overflow"` notification without losing the expression, caret, or finished state, and deletion restores entry capacity.
- Restoring `ans` context on reopen (#5): store `prev_ans`, `has_prev_ans`, and `prev_angle` on `Scientific`, populated on successful `sci_equals`, and add `sci_reopen(Scientific *s)` (called by `sci_backspace_at`, `sci_erase_at`, and finished-expression navigation) to restore `prev_ans` cleanly without allocation failure while keeping `s->text` and `s->angle` intact; repeated `=` steps forward and `MS`/`M+`/`M-` while finished still reads `s->ans` without breaking later reopen.
- Authoritative caret and error-highlight persistence (#6): add read-only `sci_diagnose_error(const Scientific *s, size_t *out_pos)` and update `engine/store.c` (`scientific()`) to encode `s->caret` as the single authoritative position, decode both `s->caret` and `Store.caret`, and deterministically recompute `error_pos`/`has_error_pos` on decode for errored unfinished expressions; §22 retains ownership of physical file recovery.
- Non-contradictory `CALC_MEMORY` rollback (#7): on resource failure during eval, `num_to_text`, or `history_add_scientific`, `sci_equals` leaves `s->text`, `s->length`, `s->caret`, `s->ans`, `s->prev_ans`, `s->display`, `s->finished`, `s->error`, `s->error_pos`, `s->has_error_pos`, and `s->history` unchanged (never moving the caret or setting `has_error_pos`), shows `"Out of memory"` notification in UI, and supports clean retry with no duplicate history.
- Real keypad notation and capture (#8): update `engine/layout.c` `scientific[]` tokens to `%`, `√(`, `÷`, `×`, `−`, `π`, and ` mod ` (keeping `(e)`, `(10)^`, `(e)^`, `(1)/(` to avoid exponent ambiguity), extend `sci_erase_at` to drop `√(` atomically, keep parser accepting both ASCII and Unicode, and drive `src/capture.c` Scientific examples through real keypad clicks and text events rather than calling `sci_insert` directly.
- Result-row error presentation (#9): when `!a->sci.finished && a->sci.error`, show the exact engine error message (`"Cannot divide by zero"`, `"Result is undefined"`, `"Invalid input"`, `"Overflow"`, `"Unfinished expression"`) in the `RESULT` row per `design/SPEC.md:113`, keep the retained editable expression (with critical translucent tint, underline at `error_pos`, and caret) in the expression row above it, and return immediately to the editable expression readout on the next edit or navigation key.
- Regional decimal, digits, and caret mapping (#10): add `scientific_format_expr` in `src/scientific.c` mapping ASCII digits to `fmt->digits`, `.` to `fmt->decimal_sep`, and `,` to `;` when `decimal_sep == ","`, building an exact `eng_to_disp` byte table used by rendering, scroll fitting, click-to-caret hit-testing, and clipboard copy/paste normalization; `scientific_text` decodes regional digits, decimal `,`, and `;` argument separator back to engine syntax.
- Cancellation and live environment changes (#11): add event-sequence tests in `tests/standard_tests.c` covering repeating digit/Backspace cancellation on pointer cancel, focus loss, Escape, and page switch with stale release rejection; pointer/pen/touch cancellation on `RESULT`; page switch preserving unfinished expression and caret; and live DPI (100 to 300), text scale (200 percent), focus, and all four High Contrast theme changes with accurate post-relayout click hit-testing.
- Explicit append vs caret APIs (#12): document in `engine/expr.h` that `sci_insert` and `sci_backspace` operate at the end while `sci_insert_at`, `sci_try_insert_at`, `sci_backspace_at`, `sci_ce_at`, `sci_erase_at`, `sci_recall_at`, and `sci_paste_expression` operate at `s->caret`; update `tests/store_tests.c` to distinguish `sci_insert` append (`2+3`) from `sci_insert_at` mid-expression edit (`20+4`) after reload.
- Stale wording reconciled (#13): `engine/keys.c` already delegates Equals and caret deletion, `src/scientific.c` exists, the root example is at `design/SPEC.md:120` (not `:127`), and `sci_ce_at`/`sci_erase_at` supersede `sci_ce`; `sci_delete_forward` is not required because plain `Delete` maps to `CE` per `design/SPEC.md:119`.
- Competitive editing advantage (#14): allow keyboard-only reopening of a finished expression via `Left`, `Right`, `Home`, or `End` (or clicking the expression row above the finished result) preserving `prev_ans`, `angle`, and unaffected terms, and add one-step `Ctrl+Z` undo in Scientific for paste, recall, and clear (yielding to History/Memory pane `Ctrl+Z` whenever the pane has focus).

**Build order:**

1. Add caret, `expr_eval_at`, auto-close `(` on equals, and `sci_paste_expression` in `engine/expr.h` and `engine/expr.c`. Done when: `tests/engine_tests.c` passes the 40-expression table and mid-expression/recall/refusal tests.
2. Add `src/scientific.c` and integrate `src/standard.h`, `src/standard.c`, `src/paint.c`, `src/clipboard.c`, `src/side_pane.c`, `src/capture.c`, and `CMakeLists.txt`. Done when: `check_native.py "Scientific"` and `standard-tests` pass.

- [x] Build with an SDK that has digits of one width and tracking, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned text` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Show and edit the whole expression in `src/scientific.c`. Done when: the state Scientific passes and the caret goes to any place in it. Cheaper substitute: the last number.
- [x] Insert each function, constant and bracket by key and by keyboard. Done when: the engine's whole function list is reached, cube root, n-th root and Ans by typing. Cheaper substitute: the keys only.
- [x] Switch degrees and radians. Done when: the same expression gives both results and the choice is kept. Cheaper substitute: degrees.
- [x] Take an expression from history and from the clipboard and edit it. Done when: a recalled expression is changed in its middle and worked out anew, and pasted text that is no expression is refused. Cheaper substitute: the result only.
- [x] Close open brackets at equals and show where an error is. Done when: a table of 40 unfinished expressions passes and the text stays. Cheaper substitute: clearing it.
- [x] Commit: `calculator: scientific`

**Test checkpoint:** `python3 tools/check_native.py "Scientific" --below-title` exits 0 on frames and layouts of the built program in both themes (failing when one element is moved by a pixel), and `engine-tests`, `store-tests`, and `standard-tests` pass all 40 unfinished expressions with exact `error_pos`/`caret`, mid-expression caret editing and `sci_recall_at`, `sci_paste_expression` validation and refusal, every keypad and keyboard function (`%` vs `mod`, `Ctrl+K` = `π`, `root(x,n)`), post-equals transitions and `CALC_MEMORY` rollback, all 5 Memory controls and shortcuts, `DEG`/`RAD` inverse trig and indicator consistency, Scientific persistence round trips, active-page keyboard traversal, scale, and contrast changes.

> **Verified:** 2026-12-25 | §16 | 856a708dfdf15a1c3b6f50c346408a2530521f77
> **Review:** `docs/reviews/d01-t02-s16.json`

## 17. Programmer

> **Started:** 2026-12-25T20:47Z

**Corrected 2026-12-25:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-25T20:37Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s17-chain1.md`.

Four bases at once, four word sizes, every bit within reach. It had no design before.

**Phase:** 2
**Needs:** display-session, menus
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see a number as the machine does.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; untrusted, malformed, oversized or truncated clipboard and history inputs; allocation failures; another program holds or clears the clipboard or files causing publication loss.

**Corrected 2026-12-25:** Verified against `sdk.json`, `CMakeLists.txt`, `engine/prog.h`, `engine/prog.c`, `engine/layout.c`, `engine/keys.c`, `src/`, `design/SPEC.md`, `design/calculator.html`, and `design/layout.json`. `sdk.json` is already pinned to green commit `2a7827b0a87b7191285a5211ea86da0a0f4311ca` where `python3 tools/sdk_ready.py --pinned menus` exits 0 (`ready`); keep that item unchecked until the Programmer build passes. Wire `src/programmer.c` into `STANDARD` in `CMakeLists.txt`, `src/standard.h` (raise `Calculator.body` from `RESULT + 3` to `128` to hold all 108 items of `programmer-bits`, add Programmer view state, `prog_expr`, `prog_pending_op` tracking, control IDs for the 4 base rows, 4 strip controls, 64 bit buttons, and `im_menu_flyout`/`im_menu_context` state for word size, shift/rotate, and base-row copy menus), `src/standard.c` (bounds, target, hit, enable, repeat, hover/down/focus, `look()`/`ask()`, dispatch, `Ctrl+C`/`Ctrl+V`, `Ctrl+M/P/Q/R/L`, `Alt+H`, `Alt+1..4`, `F5`-`F8`, `F2`, cancellation on focus/DPI/theme/switch, and `side_pane` docking at `400 + 240 = 640` DIP), `src/paint.c` (delegate Programmer body painting to `src/programmer.c`), `src/window.c` (remove the old Programmer digit/backspace/clear stub in `page_input` and cancel Programmer menus in `calculator_switch`), `src/clipboard.c` (Programmer copy/paste and Result context menu), `src/side_pane.c` (Programmer History formatting without decimal commas on `HEX`/`OCT`/`BIN`, `prog_recall`, cross-mode integer recall/refusal, and base-exact entry copy), `src/capture.c` (`programmer` and `programmer-bits` real engine captures plus menu capture states for Opus design check), `docs/guide/keys.md`, and `tests/test_public.py` (keep `TAKES`/`WINDOW` hashes and public-page checks green).

**Corrected 2026-12-25:** Plan-review findings 1 through 16 from `docs/reviews/01-calculator/D01-T02-s17-chain1.md` folded into this contract:
- Finding 1 (base switch fresh entry): Change `engine/prog.c:prog_set_base` to set `p->entering = false` while preserving `p->value`, `p->acc`, `p->pending`, `p->after_op`, and `p->carry` so `DEC 12 -> HEX -> A` produces `A` instead of `CA`; base selection in UI clears completed/unary `prog_expr` and reformats any active pending `"<acc> <op>"` in the new base. Test all 12 directed base transitions.
- Finding 2 (hostile clipboard and continuation): Add `prog_paste(Prog *p, uint64_t value)` in `engine/prog.h` and `engine/prog.c` (clears `error`, sets masked `value`, clears `entering` and `after_op` so pasting a second operand continues a pending op and pasting after `=` allows fresh entry or repeated `=`). Clipboard parsing enforces bounded length `< TEXT_CAP`, rejects control chars (`< 32 || == 127`), empty/whitespace text, malformed grouping (wrong group widths, leading/trailing/consecutive separators), fractions, mismatched base prefixes, out-of-base digits, negative sign in unsigned mode, and values outside exact signed `[-2^(bits-1), 2^(bits-1)-1]` (including `-9223372036854775808` in 64-bit signed and `-128` in 8-bit signed) or unsigned `[0, prog_mask(bits)]`. Refusal leaves `a->prog`, `prog_expr`, and `a->history` byte-for-byte unchanged with a visible error notice.
- Finding 3 (chained and state-transition operator tests): Assert independent expected results across all 17 `ProgOp` operations, pending operator replacement, chained operations, repeated equals, carry propagation from `ADD`/`SUBTRACT` into `RCL`/`RCR` (carry-in and carry-out), zero and oversized shift/rotate counts (`0`, `bits`, `bits + 1`, `> bits`), signed division/remainder including negative operands and `INT_MIN / -1`, and fresh digit entry after `=`.
- Finding 4 (word-size conversions on all three stored words): Test `prog_set_bits` during a pending operation (`acc`) and before repeated `=` (`last_operand`) across signed narrowing (truncation), signed widening (sign extension), unsigned widening (zero extension), sign reinterpretation (`prog_set_signed`), and subsequent `=` execution. Narrowing truncates high bits destructively; recovery is History recall of the prior entry or re-entry/bit toggling.
- Finding 5 (`CALC_MEMORY` on `=`): Inspect the `prog_key` return code directly in `src/programmer.c` rather than boolean `pad_programmer`; on `CALC_MEMORY`, show visible `calc_error_text(CALC_MEMORY)` notice, preserve `a->prog` (`value`, `acc`, `pending`, `last_operand`, `carry`) and `prog_expr` with no partial history entry, and verify retry succeeds recording exactly one entry.
- Finding 6 (26 px base rows vs 32 px touch target): Approved `design/layout.json:277-288` fixes base rows at `26 px` (`design/SPEC.md` line 8 says page wins on look); logged as an approved-design proposal in `docs/design-proposals.md`. Preserve exact `26 px` visuals at 100 percent scale with unambiguous non-overlapping `[y, y + row_h)` hit bounds and row growth under Windows text scaling.
- Finding 7 (max-width layout reflow): Expression line clips inside `[9..main_w-9]` and scrolls horizontally with the result (`expression_overflow`/`scroll`); main result shrinks whole pixels `43 -> 15` then scrolls with rail and Left/Right/Home/End for full 64-bit `BIN`/`DEC`/`OCT`/`HEX`; `HEX`/`DEC`/`OCT` base rows stay 1 line (shrinking down to `11 px` if needed), while `BIN` wraps at the 32-bit nibble boundary across two lines sized at the largest integer font `<= 13 px` fitting inside `row_h` without clipping or window resize; Windows text scaling grows row/strip heights and `min_height` cleanly without overlapping keypad, bits, or the 62 percent overlaid History/Memory pane.
- Finding 8 (Memory shortcuts in Programmer): `Ctrl+M` (`MS`) stores current `a->prog` via `history_word_to_num` into shared `a->calc.memory` (refused on `prog.error`); `Ctrl+P`/`Ctrl+Q` (`M+`/`M-`) add/subtract exact `Num` on top memory slot (starting from 0 if empty; refused on `prog.error`/overflow/oom); `Ctrl+R` (`MR`) recalls top memory slot via `prog_paste` only if non-empty and exact integer fits `(bits, is_signed)` (refusing empty/fractional/out-of-range atomically); `Ctrl+L` (`MC`) clears shared memory; all five bump `list_gen`/side pane, leave `a->calc` and `a->sci` untouched, and are tested with the pane open and closed.
- Finding 9 (bit-view interaction tests): Exercise actual pointer hit and keyboard activation on every one of 64 bits (`Bit 63` to `Bit 0`), inverse toggling (`0 -> 1 -> 0`), disabled-bit refusal at `BYTE`/`WORD`/`DWORD`/`QWORD`, focus recovery when narrowing disables the focused bit, and arithmetic continuation after editing the second operand in Bits view.
- Finding 10 (menu and repeat cancellation): Test digit/`⌫` repeat timing (`450 ms` / `75 ms`), touch/pen long-press on `»`/`ROL`/`ROR` opening the menu without firing the underlying key on release, outside-click dismissal without hitting underlying controls, menu containment inside window bounds at 100 to 300 percent DPI, focus restoration on `Escape`/close, and stale-release cancellation across pointer leave, `Escape`, focus loss, DPI, theme/contrast, and page switch (`Alt+1..4`).
- Finding 11 (distinct clipboard publication-loss feedback): Reuse `copy_error_message` so `IM_CLIPBOARD_ERR_LOST` preserves `"Clipboard cleared; copy failed. Try again."` (`COPY_FAILED`) distinct from `"Copy failed. Try again."`; test prep failure, temporary `BUSY` recovery, permanent `BUSY`, `LOST`, independent read-back across all four bases, and recovery (`D01 T02 §35` owns async retry).
- Finding 12 (expression display and history lifecycle): Binary op sets `prog_expr` to `"<acc> <op>"` using design labels `+`, `−`, `×`, `÷`, `mod`, `AND`, `OR`, `XOR`, `NAND`, `NOR`, `«`, `»`, `Asr`, `ROL`, `ROR`, `RCL`, `RCR`; pending op replacement updates `<op>`; chaining evaluates the intermediate (history is added only on `=`); `=` sets `"<left> <op> <right> ="` and records history unless `history.disabled`; `NOT` sets `"NOT(<prior>)"`; `±` clears completed `=` without clobbering a pending op; `C`/recall clears `prog_expr`; base switch reformats pending or clears; bit toggle keeps pending or clears. `src/side_pane.c` formats `HISTORY_PROGRAMMER` in its own base (4-digit spaces for `HEX`/`OCT`/`BIN`, regional grouping for `DEC`, no decimal commas on non-`DEC`) and recalls via `prog_recall`.
- Finding 13 (concrete checkpoint, negative mutations, and guide): Replace generic checkpoint phrases with concrete runtime assertions for every control, negative mutation checks proving tests catch wrong dispatch and stale results, and update `docs/guide/keys.md` alongside `tests/test_public.py` guarded hashes.
- Finding 14 (Programmer Store UI round trip): Verify UI -> `Store` -> `store_encode` -> `store_decode` -> UI round trip for `base`, `bits`, `is_signed`, `bits_view`, `value`, `acc`, `last_operand`, `pending`, `last_op`, `carry`, `error`, expression reconstruction (`"<acc> <op>"` if pending else `""`), continued execution, repeated `=`, and error recovery (`D01 T02 §22` owns real disk restart and failed-save recovery).
- Finding 15 (word-size menu labels): Preserve `QWORD`, `DWORD`, `WORD`, and `BYTE` as item labels with `64 bit`, `32 bit`, `16 bit`, and `8 bit` as hints and `IM_MENU_RADIO` checked state (`design/calculator.html:362`).
- Finding 16 (Windows Calculator parity): Add direct `F5`/`F6`/`F7`/`F8` (`HEX`/`DEC`/`OCT`/`BIN`), `F2` (cycle word size), and right-click / `Shift+F10` `Copy` context menu on each base row without changing the active calculation; visual carry-flag inspection is filed in `D01 T02 §37`.

**Corrected 2026-12-25:** Plan-review v2 findings 1 through 13 from `docs/reviews/01-calculator/D01-T02-s17.md` (`1dc2ffb2136bd38d9bfb0485329e3bec60d03795`) folded into this contract without altering `**Threat model:**`:
- v2 Finding 1 (signed clipboard bit patterns): Apply signed decimal limits only to signed `DEC` input; accept complete in-width bit patterns `[0, prog_mask(bits)]` in `HEX`, `OCT`, and `BIN` even when signed, and test copy-to-paste equality for negatives, signed minima, and all-ones words at every width (including base-row and History copies).
- v2 Finding 2 (typed digit overflow and signed minimum): `key_digit` returns `CALC_OVERFLOW` without dropping accepted digits and the UI shows a visible `"Overflow"` notice; keep `entering = true` across `±` on non-zero signed decimal entries so `12 ± 8` produces `-128` in signed `BYTE` (and `-9223372036854775808` in signed `QWORD`), handle Backspace on negative entries, and test pointer, keyboard, and repeated-digit input before subsequent arithmetic.
- v2 Finding 3 (indexed Memory recall): Route every selected Memory slot in `src/side_pane.c:recall_entry` on `PROGRAMMER_PAGE` through exact integer conversion and range checking into `prog_paste`, refusing fractional/oversized slots atomically and never calling `std_recall_value`.
- v2 Finding 4 (expression reconstruction on width/signedness): Reconstruct `prog_expr` immediately on word-size, signedness, base, and grouping changes (including completed binary and unary `NOT` expressions) and assert operands, result, and History together.
- v2 Finding 5 (`entering` and `after_op` persistence): Include `entering` (`12` -> round trip -> `3` -> `123`) and `after_op` (`12 +` -> round trip -> `*` -> op replacement) in the UI-to-`Store`-to-UI round-trip assertions alongside `base`, `bits`, `is_signed`, `bits_view`, `grouping`, `carry`, `pending`, `last_op`, and `error`.
- v2 Finding 6 (keypad states outside static captures): Test disabled appearance, hit refusal, focus recovery (switching `HEX -> BIN` while focused on a hex digit), keyboard traversal per base, and pending-operator ring appear/disappear outside the static captures.
- v2 Finding 7 (`Keypad`/`Bits` view selectors): Test pointer, touch, and keyboard activation of both view selectors in both directions with selected-state feedback, focus transfer, preserved arithmetic, and `Store` serialization.
- v2 Finding 8 (Result and History clipboard routes): Test Result click, Result context menu, Base-row copy, and History copy (exact ungrouped source-base text via `calculator_copy_text`, not decimal `Num`) with external read-back, error refusal, and `IM_CLIPBOARD_ERR_LOST` feedback.
- v2 Finding 9 (regional paste and `Group digits`): Test regional decimal paste (`im_number_format` digits, grouping, and minus) plus plain ASCII paste, and verify `Calculator.grouping` (`Group digits` ON/OFF) immediately updates result, expression, base rows, and History.
- v2 Finding 10 (`clear_all` carry reset): Reset `p->carry = false` inside `engine/prog.c:clear_all` on Clear (`C`) and error reset while `CE` preserves `carry`; test subsequent `RCL`/`RCR`.
- v2 Finding 11 (26 px base-row exception): Explicit approved-design exception per `design/SPEC.md` line 8 (page wins on look): `design/layout.json:277-288` fixes the four base rows at `26 px` at 100 percent scale (proposal logged in `docs/design-proposals.md`); keep exact `26 px` visuals with unambiguous `[y, y+row_h)` hit bounds, `>= 32 px` on all other controls, and growth to `>= 32 px` under Windows text scaling.
- v2 Finding 12 (narrowing Undo): Retain a 1-step reversible `ProgUndo` snapshot before destructive word-size narrowing (`new_bits < old_bits`), restored via `Ctrl+Z` (working with History disabled and pending operations).
- v2 Finding 13 (first-use defaults): Initialize Programmer UI defaults in `calculator_init` to match `design/calculator.html:232` (`HEX`, `QWORD`, `Signed`, Keypad view) while leaving `engine/prog.c:prog_init` unchanged for engine and store tests.

**Build order:**

1. Update `engine/prog.h` and `engine/prog.c` (`prog_set_base` fresh entry, `prog_paste`) and implement `src/programmer.c` wired into `CMakeLists.txt`, `src/standard.h`, `src/standard.c`, `src/paint.c`, `src/window.c`, `src/clipboard.c`, `src/side_pane.c`, and `src/capture.c`. Done when: `Calculator` and `Calculator-capture` build cleanly and `check_native.py "Programmer" "Programmer bits" --below-title` passes in both themes.
2. Add comprehensive engine, store, UI, menu, clipboard, history, memory-chord, keyboard, and negative-mutation tests in `tests/engine_tests.c`, `tests/store_tests.c`, `tests/standard_tests.c`, and `tests/test_public.py`, plus update `docs/guide/keys.md`. Done when: every test suite, `scripts/design-lint.py`, and `tests.test_public` pass.

- [x] Verify the pinned SDK exposes flyouts and menus in `sdk.json` and builds cleanly with `src/programmer.c` wired in `CMakeLists.txt`. Done when: `python3 tools/sdk_ready.py --pinned menus` exits 0 and `Calculator` builds cleanly. Cheaper substitute: an unpinned copy. Source: `tools/sdk_needs.json`, `sdk.json`.
- [x] Fix `prog_set_base` in `engine/prog.c` to clear `entering` while preserving `value`/`acc`/`pending`/`after_op`/`carry`, and add `prog_paste` in `engine/prog.h` and `engine/prog.c`. Done when: `DEC 12 -> HEX -> A` produces `A`, all 12 directed base transitions pass, and `prog_paste` continues pending ops, clears errors, and masks to word width in `tests/engine_tests.c`. Cheaper substitute: clearing `entering` only in UI click handlers. Source: `design/calculator.html:361`, `docs/reviews/01-calculator/D01-T02-s17-chain1.md` findings 1 and 2.
- [x] Show the value in four bases (`HEX`, `DEC`, `OCT`, `BIN`) with grouping, base selection, base-row `Copy` context menu, and reflow in `src/programmer.c`. Done when: state `Programmer` passes, `DEC` uses `im_number_format`, active row has `3 x 16` accent bar and Semibold value, `BIN` fits 64 ones cleanly on two lines without clipping or resize, full-width `DEC`/`OCT`/expression/result shrink and scroll without overlap at increased text scale or overlaid pane, base rows preserve exact `26 px` visuals with non-overlapping hit bounds, and base-row `Copy` copies that base without changing active state. Cheaper substitute: one base or clipped `BIN`. Source: `design/SPEC.md` "Pages", `design/layout.json`, `docs/design-proposals.md`.
- [x] Render the 36-key `PAD_PROG` keypad, `prog_expr` lifecycle, `CALC_MEMORY` error notice, and shift/rotate `im_menu_flyout` context menus in `src/programmer.c` and `src/standard.c`. Done when: all 17 `ProgOp` ops match independent expected values including chained ops, pending op replacement, repeated `=`, carry-in/carry-out into `RCL`/`RCR`, zero/oversized shift counts, signed div/mod (`INT_MIN / -1`), fresh digit entry after `=`, `NOT`/`±`/both `C` keys/`CE`/`⌫`, `CALC_MEMORY` rollback with retry recording one history entry, `Asr`/`RCL`/`RCR` via right click/long press/`Shift+F10`/Menu key, and cancellation/focus restoration across repeat timing (`450 ms`/`75 ms`), outside click, `Escape`, DPI, focus, contrast, and page switch. Cheaper substitute: visible keys only or boolean `pad_programmer` ignoring `CALC_MEMORY`. Source: `engine/prog.h`, `engine/keys.c`, `design/SPEC.md` "Pages".
- [x] Implement the 64-bit nibble toggle grid in `src/programmer.c` via `prog_toggle_bit`. Done when: state `Programmer bits` passes, pointer hit and keyboard activation toggle every one of 64 bits (`0 -> 1 -> 0`) matching `prog_toggle_bit`, bits `>= prog.bits` are disabled (30 percent opacity or system grey in High Contrast) and refused at every width, narrowing recovers focus off disabled bits, and toggling mid-operand continues arithmetic cleanly. Cheaper substitute: a static picture or partial bit range. Source: `design/SPEC.md` "Pages", `design/layout.json`.
- [x] Wire `Signed`/`Unsigned` toggle and `Word size` `im_menu_flyout` (`QWORD`/`DWORD`/`WORD`/`BYTE` labels with `64 bit`/`32 bit`/`16 bit`/`8 bit` hints and `IM_MENU_RADIO` state) in `src/programmer.c`. Done when: `prog_set_bits` converts `value`, `acc`, and `last_operand` across signed narrowing (truncation), signed widening (sign extension), unsigned widening (zero extension), sign reinterpretation (`prog_set_signed`), and subsequent `=` execution, with narrowing recovery via History recall or re-entry/bit toggling verified in `tests/standard_tests.c`. Cheaper substitute: a message, static label, or dropped hint text. Source: `engine/prog.c`, `design/calculator.html:362`, `design/SPEC.md` "Pages".
- [x] Wire Programmer history formatting/recall in `src/side_pane.c`, base-aware clipboard copy/paste in `src/clipboard.c`, and Programmer memory chords (`Ctrl+M/P/Q/R/L`) in `src/standard.c`. Done when: `HISTORY_PROGRAMMER` entries render without decimal commas on `HEX`/`OCT`/`BIN` and reopen in exact base/bits/signedness via `prog_recall` (with disabled-history respected), cross-mode integer recall works while fractional/out-of-range values refuse atomically, `Ctrl+C` copies ungrouped text in the active base with distinct `IM_CLIPBOARD_ERR_LOST` warning and isolated prep/temporary-busy/permanent-busy/read-back tests, hostile/control/malformed-grouping/prefix/fraction/negative-unsigned/out-of-range pastes (including exact signed limits like `-9223372036854775808` and `-128`) leave `a->prog`/`prog_expr`/`a->history` unchanged while valid pastes continue pending ops and repeated `=`, and all five memory chords work with pane open and closed without mutating inactive calculators. Cheaper substitute: decimal only or conflated copy error messages. Source: `design/SPEC.md` "Pages" and "Numbers", `engine/history.h`, `src/clipboard.c:111-112`.
- [x] Implement full Programmer keyboard navigation (`0`-`9`, `A`-`F`, `& | ^ ~ < > % N O L R + - * /`, `Enter`/`=`, `Delete`, `Backspace`, `F9`, `F5`-`F8`, `F2`, `Tab`/`Shift+Tab`, 2D arrows in keypad and bit view, `Shift+F10`/Menu key, `Alt+H`, `Alt+1..4`, `Ctrl+C`, `Ctrl+V`, `Esc`), Programmer UI-to-`Store`-to-UI round-trip tests, negative mutation checks, and `docs/guide/keys.md` + `tests/test_public.py` hash updates. Done when: every key and chord has an executable assertion (including `CALC_DIV_ZERO` recovery), UI-to-`Store`-to-UI round trips preserve base/width/signedness/view/value/acc/last_operand/pending/last_op/carry/error/expression reconstruction and continued execution (`D01 T02 §22` owns real disk restart and failed save), negative mutations catch wrong dispatch and stale results, and `tests.test_public` passes. Cheaper substitute: digits `0`-`9` only or skipped UI-to-Store tests. Source: `design/SPEC.md` "Keyboard, touch and screen reader", `engine/layout.c`, `engine/store.c:242-267`.
- [x] Commit: `calculator: programmer`

**Test checkpoint:** `python3 tools/check_native.py "Programmer" "Programmer bits" --below-title` exits 0 on frames and layouts of the built program in both themes (and fails when one element is moved by a pixel), and `engine-tests`, `store-tests`, `standard-tests`, `python3 scripts/design-lint.py`, and `python3 -m unittest tests.test_public` pass with concrete runtime assertions for all 12 base transitions, 64 ones in `BIN` reflow, all 17 `ProgOp` ops (chained, replaced, repeated `=`, carry-in/out, zero/oversized shifts, signed `INT_MIN / -1`), `CALC_MEMORY` rollback and retry, all 64 bit hits/toggles/disabled refusal/focus recovery, word-size conversions on `value`/`acc`/`last_operand`, `prog_expr` and history lifecycle (disabled-history included), `Ctrl+M/P/Q/R/L` pane open/closed, isolated clipboard copy/paste/LOST/hostile-input refusal, repeat/menu/cancellation across DPI/focus/contrast/page switches, full keyboard (`F5`-`F8`, `F2`, `A`-`F`, digit `C` vs `Esc` Clear), UI-to-`Store`-to-UI round trips, negative mutation checks, DPI `100` to `300` percent, text scaling, and High Contrast themes.

> **Verified:** 2026-12-26 | §17 | 50bd55f5538760d9af0206c18e2fda6a1882e4bf
> **Review:** `docs/reviews/d01-t02-s17.json`

## 18. Converter

Twelve categories, one page.

**Phase:** 2
**Needs:** display-session, menus
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** know what it is in the other unit.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/converter.c`. Done when: the state passes.
2. Convert in all units. Done when: each equals the engine.

- [ ] Build with an SDK that has flyouts and menus, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned menus` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [ ] Show both values, their units and three more results in `src/converter.c`. Done when: the state Converter passes. Cheaper substitute: two fields.
- [ ] Type on either side. Done when: the side that is typed on is bold and the other follows. Cheaper substitute: one direction.
- [ ] Choose units from a menu with names and signs. Done when: each of the 101 units is reached by keyboard and by its first letters. Cheaper substitute: arrows.
- [ ] Swap with one key. Done when: the two change places. Cheaper substitute: choosing again.
- [ ] Commit: `calculator: converter`

**Test checkpoint:** `python3 tools/check_native.py "Converter" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

## 19. Date calculation

The difference between two dates, and a date some time away.

**Noted 2026-12-26:** SDK commit `ade85f1f7` (already included in pinned `7ef83b594bc9`) ships `ui/controls/calendar_view.h` (example in `samples/gallery/calendar_view.c`); wire `im_calendar_view_focus_peer` and `im_calendar_view_activate` into window automation for screen-reader day focus and activation, and allocate 7 runs of chosen-days memory per selectable range. Still waits on the SDK date picker (D05 T01 §53) and D01 T02 §14.

**Phase:** 2
**Needs:** display-session, dates, menus
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** count the days.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/dates_page.c`. Done when: three states pass.
2. Type dates. Done when: the system's form is understood.

- [ ] Build with an SDK that has the calendar view, the date picker and the number box and flyouts and menus, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned dates` and `python3 tools/sdk_ready.py --pinned menus` exit 0 and the build passes. Cheaper substitute: an unpinned copy.
- [ ] Show the difference in `src/dates_page.c`. Done when: the state Date calculation passes and the order of the two dates does not matter. Cheaper substitute: days only.
- [ ] Add and subtract years, months and days. Done when: the state Add to a date passes and each box takes 0 to 999. Cheaper substitute: days only.
- [ ] Choose a date from the calendar or by typing. Done when: the state Calendar passes, and typed dates in the system's order are read. Cheaper substitute: the calendar only.
- [ ] Write dates and the first day of the week as the system does. Done when: a table of 20 languages passes. Cheaper substitute: English.
- [ ] Commit: `calculator: dates`

**Test checkpoint:** `python3 tools/check_native.py "Date calculation" "Add to a date" "Calendar" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

## 20. Settings

Each setting acts at once and is kept.

**Phase:** 2
**Needs:** display-session, settings
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** make it one's own.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Corrected 2026-12-26 (D01 T02 §33):** Include the `Live preview` switch card under `Numbers` in `src/settings.c` (with keyboard operation, accessible checked state, and calling `calculator_set_live_preview`), verifying rendered preview updates, surviving unfinished expression and caret across page switches, and unchanged non-Scientific displays. -> XREF: D01 T02 §33

**Build order:**

1. Write `src/settings.c`. Done when: the state passes.
2. Turn each one both ways. Done when: each is read back.

- [ ] Build with an SDK that has switches, menus and the content dialog, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned settings` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [ ] Read back the stored System, Light or Dark preference and show theme, digit grouping, angle, history and About in `src/settings.c`. Done when: the state Settings passes. Cheaper substitute: a dialog.
- [ ] Apply each at once on every page. Done when: result, history and converter group digits, or do not, in the next frame. Cheaper substitute: a restart.
- [ ] Ask before turning history off removes what is there. Done when: Cancel keeps it. Cheaper substitute: removing it in silence.
- [ ] Show version, licence and notices in About. Done when: each equals the files in the archive. Cheaper substitute: a link.
- [ ] Commit: `calculator: settings`

**Test checkpoint:** `python3 tools/check_native.py "Settings" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

## 21. Keep on top

> **Started:** 2026-12-23T14:30Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T11:40Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s21-chain1.md`.

A small Standard calculator that stays in front of other windows. The SDK has the window's side of it (`im_window_set_topmost`, `im_window_set_max_size`, placement).

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** have it at hand while working elsewhere.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard, whose text is anything at all; Windows refuses a size, a limit or the order of the windows halfway; the screen is smaller than the window, its scale changes or it is taken away while the small window is open; a key or button is held while the window changes.

**Corrected 2026-12-23:** the plan said that Escape goes back, and `design/SPEC.md` "Keyboard" gives Escape to C. Both hold: Escape lets go of a held button first, closes the result's menu next, clears a sum after that as it does everywhere, and goes back only from a calculator that is empty already. So nobody loses the small window by clearing a sum. Empty means that no error, no expression and no other number than 0 is shown: after `5 + 0` and after `5 - 5 =` Escape clears first, and one that is held does no more than one step.

**Limits:** the history and memory pane does not exist yet; §15 hides it in the small window and brings it back, and until then Alt+H does nothing here. Contention for the clipboard, its retries and its messages are §13's; this section only lets the small window through where `src/clipboard.c` lets Standard through, with the same code behind it. What the other pages do with a number is §16's to §19's. The SDK keeps every window inside the work area of a screen, so on one lower than 305 points the lower keys can be out of reach; the button that goes back is at the top.

**Build order:**

1. Write `src/small.c`. Done when: the state passes.
2. Work in another window. Done when: it stays in front.
3. Go back. Done when: both windows have their old places.

- [x] Build `src/small.c` with the sources of `CMakeLists.txt` and draw the small window in it, with its own keypad wherever a key is found, enabled, pressed, repeated or reached by an arrow, `src/paint.c` and `engine/layout.c`: 248 x 305, no first row, no memory and no row of percent, reciprocal, square and root, the button that goes back in the title bar. Done when: the capture holds the design's sum and every element of the small window, the state Keep on top equals its whole frame and layout in both themes in `tests/test_window.py`, not its caption alone, the state Standard still equals its own, and an ordinary start of `Calculator.exe` takes no such state. Cheaper substitute: Standard with parts hidden.
- [x] Change to it with the button beside the page's name and stay in front, in `src/small.c`. Done when: mouse, touch, pen, Tab with Enter and Tab with Space press it once each, `tests/capture_switch.py` finds the real window above one that is opened later and brought to the top, and no longer once it is the full window again; its width goes from 248 to 400 and its height stays 305, a smaller, wider or higher size is refused, and minimized, maximized and restored it is still the small window, no larger than its limits and in front. Cheaper substitute: a small window that others cover.
- [x] Go back with its button in the title bar in `src/window.c`. Done when: it is drawn as the layout has it and takes a press on the whole height of the title bar, 32 points; mouse, touch, pen, Enter and Space press it, leaving it cancels, Tab reaches it, `tests/capture_switch.py` finds it a control and the strip beside it a place to drag, also where the title bar gets narrow, and the native buttons still answer. Cheaper substitute: the mouse alone.
- [x] Go back with Escape in `src/standard.c`. Done when: each of the four meanings above has its test with real key events in this order, and in the full window Escape is C as before. Cheaper substitute: going back at once.
- [x] Give each page its own window. Done when: size and place are those from before, a maximized window is maximized again, and Alt with 1, 2, 3 or 4 opens that page from the small window at its own size, not in front, and with exactly what `calculator_switch` hands over from Standard: a number goes to Scientific unless one of the two shows an error or Scientific has something half typed, which stays. Cheaper substitute: the first size.
- [x] Remember the size and place of each of the two until the program closes (the next start is §22's). Done when: `small_tests` in `tests/standard_tests.c` moves and sizes both and finds each where it was, a change of scale in the small window keeps both whole, and a place that is on no screen any more comes back on one. Cheaper substitute: one place.
- [x] Keep the sum through both changes. Done when: with a number half typed, a waiting operator, a result with its repeated equals, an error, a kept memory and a third, each goes on in both directions exactly as without the change; a third is copied as 1/3, a refused text changes nothing, and Ctrl+V takes a number; and the keys that the small one leaves out act from the keyboard. Cheaper substitute: a new start.
- [x] Refuse half a change in `src/small.c`. Done when: with a size, a limit, the order of the windows or the place refused by Windows, in both directions, the window that was there stays with its size, limits, order, place and sum, also a maximized one, says "Keep on top failed" or "Full view failed", and the next try works; where Windows refuses the way back too, the window closes and the program ends with exit code 3, as after any window that it cannot draw. Cheaper substitute: ending the program each time.
- [x] Press every key of the small window. Done when: each does what its label says, once: a digit, the decimal sign, the change of sign, an operator, equals, CE, C and Backspace by mouse, touch and pen, against numbers written in the test; the keys that are left out and the memory keys each act from the keyboard; Tab, Shift+Tab and the arrow keys reach what they should; a held digit or Backspace repeats after 450 ms and then every 75 and a button or key held through the change of windows does nothing in the new one. Cheaper substitute: comparing pictures.
- [x] Show every result that Standard shows. Done when: a long number gets smaller and then scrolls with Left, Right, Home and End, an error stands there with the operators pale and the next digit ends it, a click says Copied, and the menu opens, copies and gives the focus back. Cheaper substitute: the design's one result.
- [x] Draw only what changed in the small window too. Done when: `small_inputs` in `tests/standard_tests.c` presses every key by mouse, touch and pen, moves with Tab and the arrow keys and types at 100, 125, 150, 200 and 300 percent, each picture equals a whole one, and a hover or press stays under 8 percent, or 21 where it enters or leaves the result, which is 16 percent of this window, with its own constant, one thousandth over which fails; a number has the 30 percent of §29. Cheaper substitute: the whole small window each time.
- [x] Say it in `docs/guide/standard.md`, `docs/guide/keys.md` and the table of `README.md`. Done when: both meanings of Escape are there, `docs/screenshots/` has the small window in both themes from `page.screenshots` of `app.json`, and `tests/test_public.py`, which reads the state from this file and no longer takes Standard for the only page that works, passes before the stamp and, with the row at works, in the commit of the stamp. Cheaper substitute: the README alone.
- [x] Commit: `calculator: keep on top`

**Test checkpoint:** `python3 tools/check_native.py "Keep on top" Standard` exits 0 on frames and layouts of the built program in both themes and fails when one element is moved by a pixel, `python3 -m unittest tests.test_engine tests.test_window` exits 0, and `python3 ../SDK/tools/prove.py .` exits 0 after the commit.

> **Verified:** 2026-12-25 | §21 | a479f35304c50ffe1ae40697bc3fd96103d88044
> **Review:** `docs/reviews/d01-t02-s21.json`

## 22. What waits for the next start

Close it and find it as it was.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** go on where one stopped.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** the file can be missing, cut short, damaged, read-only or written by a newer version; two copies of the program can run; the program can be killed during a write.

**Corrected 2026-12-25 (Plan review a423306 gap 9):** Restart read-back must explicitly verify destructive History and Memory mutations: removing one of equal-looking duplicate rows and clearing a single list preserve exact surviving entries, order, per-entry decimal precision (`places`), inactive-list contents, and empty-list restoration across restart and after a failed-save retry.

**Corrected 2026-12-26 (D01 T02 §32 plan review chain 1 finding 6):** Restart round-trip and failed-save retry tests (locked file, full disk, interrupted save) must also verify per-entry memory arithmetic (`M+`/`M−`) and `Ctrl+Z` undo, preserving exact values, list order, and per-entry decimal precision (`places`). -> XREF: D01 T02 §32

**Corrected 2026-12-26 (D01 T02 §33):** Restart persistence and failed-save retry tests (interrupted writes, full disks, sharing violations) must also verify Scientific `Live preview` (`EXT_LIVE_PREVIEW`) via `scientific_to_store` and `scientific_from_store`, asserting the rendered preview result, surviving unfinished expression and caret across page switches, and unchanged non-Scientific displays for both enabled (`true`) and disabled (`false`) states and after successful save retry. -> XREF: D01 T02 §33

**Corrected 2026-12-26 (D01 T02 §37):** Restart persistence and failed-save retry tests (interrupted writes, full disks, sharing violations, and damaged storage recovery) must also verify Programmer `prog.carry` and its rendered `Carry 0` / `Carry 1` strip indicator via `programmer_to_store` and `programmer_from_store`. -> XREF: D01 T02 §37

**Corrected 2026-12-27 (D01 T02 §38):** Application startup/close restart persistence and failed-save recovery tests (interrupted writes, full disks, sharing violations, concurrent writers, and damaged storage recovery preserving the last valid state) must also verify Programmer persistent shift and rotate modes (`prog_shift_arith` and `prog_rotate_carry`, `EXT_PROG_SHIFT`) via `programmer_to_store` and `programmer_from_store` across all four combinations, including reverting to defaults and saving again, and real Windows filesystem tests must verify symlink and junction redirection of the Calculator state directory or `state.bin` during load, save, and quarantine (verifying pinned SDK `im_file_lock`/`im_read`/`im_move` path policy, refusal without writing to external targets, external target preservation, and recovery). -> XREF: D01 T02 §38

**Build order:**

1. Keep it in `src/store_file.c`. Done when: each page comes back.
2. Break the file. Done when: the program starts.

- [ ] Save after each change, at most once a second, and on final close in `src/store_file.c`. Done when: a killed program loses no more than a second, the last close wins, damage is announced once and failed saves stay visible until retry succeeds. Cheaper substitute: on closing only.
- [ ] Come back to page, value, history, memory, units and window. Done when: each is read back for each page, including exact surviving entries, order, per-entry decimal precision (`places`), inactive-list preservation, and empty-list restoration after duplicate removal, single-list clear, and failed-save retry. Restore both dates, calculation mode, Add or Subtract and all three offsets and recalculate the result. Cheaper substitute: the page.
- [ ] Start a new user with Standard and 0. Done when: no demo entry is ever there. Cheaper substitute: the fixture.
- [ ] Bring the window back inside a screen that is still there. Done when: a removed monitor never hides it. Cheaper substitute: the old place.
- [ ] Commit: `calculator: what waits for the next start`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

## 23. Screen reader

Everything that can be done by eye can be done by ear.

**Phase:** 2
**Needs:** display-session, uia
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Keyboard, touch and screen reader" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** use all of it without seeing it.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Corrected 2026-12-26 (D01 T02 §32 plan review chain 1 finding 11):** Per-entry memory `M+`/`M−` buttons must carry row-specific UIA accessible names, changed-value announcements, and disabled reasons. -> XREF: D01 T02 §32

**Corrected 2026-12-26 (D01 T02 §33):** Scientific live preview state and updates must expose UIA screen-reader announcements without duplicating final Equals announcements. -> XREF: D01 T02 §33

**Corrected 2026-12-26 (D01 T02 §36):** Scientific diagnostic error hints and paste refusals must announce the actionable hint and offending position once through UIA live regions, avoid duplicate announcements on repaint, and withdraw stale error information after correction. -> XREF: D01 T02 §36

**Corrected 2026-12-26 (D01 T02 §37):** Programmer's read-only `Carry 0` / `Carry 1` status indicator must expose a discoverable UIA status element with its initial value and change announcements without adding an extra Tab stop or duplicating result announcements, verified with Windows UIA client assertions. -> XREF: D01 T02 §37

**Corrected 2026-12-27 (D01 T02 §38):** Programmer persistent shift/rotate keys (`»`/`ASR`, `ROL`/`RCL`, `ROR`/`RCR`), their radio context menus (checked and unchecked items, disabled error states, and 1-bit rotate commands), and Bits-view `F3`/`F4` mode-toggle refusal announcements must expose accurate live UIA accessible names, radio states, and single-fire announcements verified with Windows UIA client assertions. -> XREF: D01 T02 §38

**Corrected 2026-12-27 (D01 T02 §39):** Scientific first-row Undo and Redo toolbar buttons (`Name`, `AcceleratorKey` `"Ctrl+Z"` / `"Ctrl+Y"` and `"Ctrl+Shift+Z"`, `Invoke` pattern support, disabled refusal, live `IsEnabled`, dynamic tooltip `HelpText` distinguishing empty stacks from History/Memory pane precedence and naming the operation when available, focus changes, availability changes, and single announcements) and Scientific Result context-menu Undo/Redo items must be verified with live Windows UIA client assertions. -> XREF: D01 T02 §39

**Build order:**

1. Expose the live elements. Done when: a Windows client reads them.
2. Walk the program by ear. Done when: the walk passes.

- [ ] Build with an SDK that has the screen reader bridge, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned uia` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [ ] Give every control its name, role, state and action through the SDK's bridge in `src/accessible.c`. Done when: a Windows client finds each element of `design/layout.json` that can be used, under the same name. Cheaper substitute: a static list.
- [ ] Read results as numbers and operators by name. Done when: the recorded speech for 50 results and keys passes, "times" for the sign and the base in Programmer. Cheaper substitute: reading the whole window again.
- [ ] Say why a disabled key is disabled and that a result was copied. Done when: each is told once and a Windows client reads it. Cheaper substitute: silence.
- [ ] Let nothing of a closed window live on. Done when: a client that holds an element gets the answer Windows defines, and memory is given back. Cheaper substitute: leaving it to the end.
- [ ] Say a result and an error once, when it happens. Done when: the recorded announcements equal the script. Cheaper substitute: silence.
- [ ] Keep the focus where it was after a menu, a dialog and a change of theme. Done when: the walk passes 100 times. Cheaper substitute: the first control.
- [ ] Commit: `window: screen reader`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

## 24. Resize and maximise

The keys grow, the type with them, and the pane comes when there is room.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** have it as large as one likes.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Extend `src/window.c`. Done when: every size passes.
2. Maximise. Done when: each page uses the room.

- [ ] Keep each page usable at its least size in `src/window.c`. Done when: no window can be made smaller than the contract says and none is cut at it. Cheaper substitute: any size.
- [ ] Grow keys and type evenly. Done when: the engine's boxes are drawn at 30 sizes and the type follows in steps. Cheaper substitute: small signs on large keys.
- [ ] Open and close the pane as room comes and goes, when it was asked for. Done when: the sizes around 560, 714 and 640 pixels pass both ways without flicker. Cheaper substitute: once.
- [ ] Commit: `calculator: resize and maximise`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

## 25. Every scale, contrast and size

The frames are proved at 96 DPI, some of them without the title bar. This proves the rest, whole.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Scale and contrast" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see it well on any screen.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Run every state whole. Done when: `python3 tools/check_native.py` passes for all of them.
2. Run every state at six scales. Done when: nothing is cut or blurred.
3. Run high contrast. Done when: every state can be read.

- [ ] Compare every state of the design with nothing left out. Done when: `python3 tools/check_native.py` without a state or an option passes. Cheaper substitute: the states that are new.
- [ ] Walk every entry of every menu and pane. Done when: each opens its place or does its work, and every state can be reached without `--design-state`. Cheaper substitute: the entries that are new.
- [ ] Draw every state at 100, 125, 150, 200, 250 and 300 percent. Done when: each element's box is the 96 DPI box times the scale, rounded once, and no text is cut. Cheaper substitute: stretching the picture.
- [ ] Move the window between two monitors of unlike scale. Done when: the next frame is sharp and nothing typed or played is lost. Cheaper substitute: a restart.
- [ ] Draw every state in the four Windows contrast themes with system colours. Done when: each state can be read without colour, and focus is always visible. Cheaper substitute: the dark theme.
- [ ] Honour reduced animation, larger text and right-to-left order. Done when: each setting has a test that reads it back from the frame. Cheaper substitute: ignoring it.
- [ ] Commit: `window: every scale and contrast`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

## 26. Answers to the OS roadmap

`docs/os-roadmap.md` is what Impossible OS asked for. This takes the place of T01 §6.

**Phase:** 3
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `docs/os-roadmap-answers.md`. Done when: every item has its answer.
2. Build what is wanted and missing. Done when: each has its test.

- [ ] Answer each item with the test that shows it, or why it is left out. Done when: `tests/test_roadmap.py` finds an answer for every item and fails on a removed one. Cheaper substitute: a summary.
- [ ] Build the items that are missing and wanted. Done when: each has its own test. Cheaper substitute: noting them.
- [ ] Commit: `calculator: every item of the OS roadmap is answered`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

## 27. Endurance, notices and the archive

What a person downloads, proved over time.

**Phase:** 3
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Run it long. Done when: the record is committed.
2. Pack it. Done when: a clean Windows runs it.

- [ ] Drive the program with random input for 20 real minutes in `tools/soak.py`, apart from `prove.py`. Done when: memory, handles and frame time at the end are within 2 percent of those after five minutes, and a planted leak is found. Cheaper substitute: a minute.
- [ ] Start it in under 300 ms and use under 40 MB, measured by `tools/measure.py`. Done when: both are in `docs/performance.md` with commit and machine. Cheaper substitute: a guess.
- [ ] Take the title bar away before the window first shows, through a caption that the SDK sets when it opens a window; today `calculator_caption` in `src/window.c` does it inside the first picture. Done when: the first picture is the only one that a start draws, and in 1,000 starts under load no window shows its page a title bar's height (30) too low, as 3 of about 2,700 did on 2026-12-23. Cheaper substitute: a second picture after the first.
- [ ] Pack program, licence and the notices of Selenium UI and Impossible Symbols in `tools/package.py`. Done when: two runs give the same bytes, and leaving out a notice fails. Cheaper substitute: a link.
- [ ] Install, run and remove it on a clean Windows. Done when: nothing is left but what the person made. Cheaper substitute: the developer's machine.
- [ ] Tell what Calculator does in `README.md` with pictures made by the program. Done when: each picture equals its state and no feature is named that is not there. Cheaper substitute: pictures of the page.
- [ ] Set the version in `app.json` and write `CHANGELOG.md`. Done when: the program's own version equals it. Cheaper substitute: 0.0.0.
- [ ] Commit: `release: endurance, notices and archive`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .`, `python3 tools/soak.py` and `python3 tools/package.py` exit 0 on one commit.

## 28. The operator's look

The design was approved by eye, so the program is looked at too. No other section waits for this one.

**Phase:** 99
**Needs:** operator
**Surface:** yes
**Fidelity:** `design/SPEC.md` "What is decided" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** judge it as its user will.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Show every state from the archive. Done when: the operator has used it.
2. File what comes of it. Done when: each remark has an owner.

- [ ] Show the program from the archive on the operator's own screen. Done when: `docs/operator-look.md` has Approved or a remark for each state, in the operator's words. Cheaper substitute: a recording.
- [ ] File each remark as a section with `add-todo`. Done when: `docs/operator-look.md` names the section beside each. Cheaper substitute: a note.
- [ ] Commit: `docs: the operator's look`

**Test checkpoint:** `python3 scripts/todo-graph.py validate` exits 0 with each remark of `docs/operator-look.md` owned by a section.

## 29. Speed and resource limits

> **Started:** 2026-12-23T09:28Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T06:37Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s29-chain2.md`.

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T22:44Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s29-chain1.md`.

**Corrected 2026-12-23:** §31 comes first. The SDK's own probe (`tools/program_limits.py`, since 8a4589b7) asks the window itself when the picture with an input was finished, and it never lets processor time stand for the clock: on a computer too busy to tell, the build stops without a number. So hover, press, start, idle time, size and private memory are measured there with the limits of `app.json`, and this section measures what that probe cannot: digits, operators, and what sums leave behind.

Hover and clicks answer at once, and a slow or wasteful build fails.

The operator found the build of 2026-12-22 16:06 sluggish at 150 percent on a busy computer: hover about 500 ms late, a clicked digit about 1 s late. One redraw took 57 to 79 ms, because every change draws the whole window again: `src/standard.c` and `src/window.c` invalidate all of it, and `src/paint.c` draws the background gradient, the caption and every key. The SDK's `inset` in `ui/draw.c` also works out a corner's curve more often than a row needs it. It comes straight after §10, before every other open section.

On 2026-12-22 20:44 the operator decided: "Speed tests and low resource usage tests should be build into all Impossible repos." The first limits are the Watcher's proposal, and a measurement may correct one: 50 ms from input to picture at 150 percent; 500 ms from start to the first picture; no processor time in 10 idle seconds; memory, handles and drawing objects after 1,000 actions as after 100; program size and private memory as measured plus a tenth. Where a busy computer blurs a time, a count of the work decides. The SDK builds the shared check; §31 moves Calculator to it. §27 keeps its stricter 300 ms start and 40 MB.

**Corrected 2026-12-23:** The SDK made its corners cheaper itself (f3e7aa86 and 50503421, in the pinned 5d562437), so Calculator sends no drawing change of its own and the item for it is gone. Input to picture is measured by a probe of its own, `tests/limits_probe.py`, and not in `tests/capture_switch.py`, whose walk stops at the first fault and has no numbers. Windows' own Move and Size take the real pointer, so nothing here starts them. On the new SDK a whole redraw stays under 50 ms on this computer, so the build before this section no longer fails by time: the count of pixels decides that, and a planted delay proves the times.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Keypads" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see the key react under the pointer and the digit appear on the click.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it. The look does not change.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale, activation and focus change at any moment; a resize or a menu while only a part is redrawn; other programs that keep the processor busy. Python 3 on WSL starts Windows Python on the SDK private desktop. The probe is the only writer of its result, in a new temporary folder that is removed; it follows no link and takes no input from outside the project. A program that hangs or never shows is ended with its desktop, and the run fails. A result that is cut short, a full disk and a file that is held open each fail the run, never pass it.

**Build order:**

1. Measure input to picture on the real window. Done when: the test fails with a planted delay.
2. Redraw only what changed over a kept background. Done when: the test passes and no frame differs.
3. Hold every limit in the project's own tests. Done when: each planted fault is refused.

- [x] Measure digits and operators in `tests/limits_probe.py`, at the scale of the display and named with it, from the click to the finished paint; hover and press are the SDK's to measure (§31). Done when: `tests/test_limits.py` fails if the median of 27 digits or operators is over 50 ms in each of three rounds; the readout is read back from the window's own pixels after each sample, so one that comes late or never fails while its key looks right. Windows delivers the timed picture by itself, without `UpdateWindow`, so a picture that is asked for at once and shown late fails; and an operator counts only once the ring of the waiting operator shows too, so a planted missing ring fails. Cheaper substitute: timing the drawing without a window. Limit: the 150 percent claim holds where the display has it, as here.
- [x] Keep the drawn background in `src/surface.c`. Done when: it is drawn again only after a change of size, scale, theme, contrast, transparency, backdrop or activation, a failed allocation draws it directly with the same pixels and the next paint keeps it again, and closing leaves no memory. Cheaper substitute: drawing the gradient in each paint.
- [x] Copy only the asked part to the window in `src/surface.c`. Done when: pixels outside the asked parts keep a planted colour. Cheaper substitute: copying the whole surface.
- [x] Ask for only the changed parts in `src/standard.c`. Done when: a planted hover that asks for its key only at the next tick fails; a move inside one key asks for nothing and returns unhandled, because the SDK draws the whole window after a handled event that asked for nothing; hover and press ask for the keys they leave and enter with their focus rings; a digit asks for the readouts and what it enabled or disabled; and a refused part becomes the whole window. Cheaper substitute: the whole window for each event.
- [x] Draw only the parts asked for in `src/paint.c`. Done when: after each input, and after several inputs before one paint, the window equals a whole redraw pixel for pixel, in both themes and contrast, with and without the backdrop, active and inactive, and at 100, 125, 150, 200 and 300 percent, and after the same window goes from any of these to the next, or is made larger and smaller at the same scale, with parts still waiting. Cheaper substitute: comparing one state.
- [x] Feed that comparison in `tests/standard_tests.c` with every key by mouse, touch and pen, a cancelled press, focus moves, a held digit, a notice that ends, long numbers that scroll, an error and its recovery, an open menu that is dismissed, and another page and back. Done when: a control left out of a part fails it, and the described items show the new number, hover and press. Cheaper substitute: three sample inputs.
- [x] Count the pixels that each input makes `src/surface.c` draw, not those it asked for, in `tests/standard_tests.c`. Done when: each share is defined once, as a named constant beside `allowed`, and one thousandth over it fails; a planted whole drawing of which only the asked part is copied fails; on any computer, however busy, a hover or press over 8 percent of the window fails, or over 17 percent where it enters or leaves the result, whose box alone is 11, and so does a clicked, typed or repeated digit or Backspace over 30 percent, but an input that switches keys on or off, as at the start and end of an error, may add the area of exactly those keys; only a menu that opens or closes and another page may draw everything, and the test counts them. **Corrected 2026-12-23:** it said 30 percent for every digit, which the item above that asks for the keys a digit enabled made impossible after an error: ten keys come back, 53 to 58 percent with the number. Cheaper substitute: times alone.
- [x] Write every time and resource limit of the own test as a fixed number in `tests/limits.json` and check it in `tests/test_limits.py`; the shares of the window belong to the item above and the shared limits to `app.json`. Done when: a missing or unknown limit, a missing or unknown number and a value one above its limit each fail by name, a probe that ends early or leaves its result cut short or without all its samples fails, and so does one that cannot write or close its result, even where the file is complete, or whose folder stays locked for 5 seconds, while one that is freed sooner is removed. Cheaper substitute: numbers inside the test.
- [x] Draw the whole keypad in the first picture in `src/paint.c`; the SDK times that picture and the idle seconds (§31). Done when: `tests/standard_tests.c` finds the first picture of a new window equal to a later whole one pixel for pixel, with every control described and nothing asked for afterwards, and a planted first picture without one key fails. Cheaper substitute: timing a background.
- [x] Compare private memory, handles, GDI and USER objects after 100 and after 1,000 actions in `tests/test_limits.py`. Done when: they are equal, but for memory within the limit file's margin of 1 MB, every sum looks like the same number typed, where the nine digits and the two sums each look different, so a wrong sum and a readout that always shows one number fail (the look of a number itself is held by the approved frames), and a planted leak of each kind fails. Cheaper substitute: memory alone.
- [x] End a program that does not answer in `tests/limits_probe.py`. Done when: a planted program that never shows its window and one that stops answering each fail within 30 seconds, and neither it nor its folder is left. Cheaper substitute: waiting for the suite's own limit.
- [x] Record hover, press, digit, operator, whole redraw, start, idle, memory, handles, drawing objects and size before and after in `docs/performance.md`. Done when: each has its commit, SDK commit, scale and machine, and the SDK's cheaper corners have a row of their own. Cheaper substitute: a sentence that it is faster.
- [x] Commit: `calculator: speed and resource limits`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit, the drawn-pixel test fails when partial redraw is reverted, the input-to-picture test fails with the planted delay, and `python3 tools/check_native.py Standard inactive-window` passes.

> **Verified:** 2026-12-23 | §29 | 19fbd7a4787eb7dc087d1f52a869480e051f0d5b
> **Review:** `docs/reviews/d01-t02-s29.json`

## 30. Build and test on GitHub

> **Started:** 2026-12-23T09:16Z

The whole build and suite run on this computer only, where a proof waits up to two hours for its turn. The repository is public, so GitHub's Windows machines do the same work for nothing, for every push and beside each other. Found by the search on 2026-12-23: only `native-input.yml` and `pre-commit-commits.yml` exist, and no open section owned a build there. A first try stands in `build.yml` since the day it was filed, so that the plan names what a machine there really does.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** GitHub-hosted runners with read-only access to the contents and no secret; a push to any branch of this repository; a pull request from a stranger runs their code there and nowhere else; the SDK and the tools come from the commits and sums that this repository names; a slow or shared machine.

**Build order:**

1. Build and test with the pinned SDK in `.github/workflows/build.yml`. Done when: a push to a branch gives a green run of the whole suite.
2. Say what stays on this computer. Done when: `AGENTS.md` and `docs/building.md` name both.

- [x] Run `app_build.py` with every test for each push on `windows-latest` in `.github/workflows/build.yml`, with the SDK of `sdk.json`. Done when: the run of a branch is green, its log names every `tests/test_*.py` of that commit and skips only what `docs/building.md` lists with its reason and the place that proves it, the limits print their numbers, and a push with a planted wrong sum in `engine/standard.c` is red. Cheaper substitute: a build without tests.
- [x] Give each push a run of its own in `.github/workflows/build.yml`. Done when: the same commit on two branches has two runs that both end, and a new push to a pull request replaces its older run. Cheaper substitute: one run for each commit.
- [x] Hold the workflow's limits in `tests/test_public.py`. Done when: the test fails if `build.yml` may write, names a secret, runs on a machine of ours, takes `pull_request_target`, or checks out another SDK than the full hash of `sdk.json`. Cheaper substitute: reading it.
- [x] Run the engine's tests with AddressSanitizer and UndefinedBehaviorSanitizer through `tools/sanitize.sh` on `ubuntu-latest` in the same file. Done when: a planted read past the end of a buffer fails the job, and a planted signed overflow alone does too, with UndefinedBehaviorSanitizer's own message. Cheaper substitute: the Windows run alone.
- [x] Say in `AGENTS.md` and `docs/building.md` that a whole build is proved on a branch `waiting/<name>` and what stays here: `prove.py` before a stamp that asks for it, the comparison of WSL and Windows, frame times on a real screen and targeted tests. Done when: `tests/test_public.py` finds the workflow under the name that `docs/building.md` gives. Cheaper substitute: a chat message.
- [x] Commit: `ci: build and test every push`

**Test checkpoint:** `gh run list --workflow build.yml --event push --commit <the full hash of this section's last commit on main>` shows a run in which both jobs succeeded, and `python3 -m unittest tests.test_public` exits 0.

> **Verified:** 2026-12-25 | §30 | 926d5bfadf2e43c77d47cd863be215a848b40cd5
> **Review:** `docs/reviews/d01-t02-s30.json`

## 31. The SDK's shared limits

> **Started:** 2026-12-23T17:59Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T08:53Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s31-chain1.md`. What changed: the item of the limits asked for "the measured number plus a tenth", which every growth of the program would have raised. It says now that the measurement is the one of the day the limit is set, because `docs/performance.md` leaves raising a limit to the operator. Nothing else is built anew.

The SDK measures speed and resources of every program itself since 8a4589b7, on the real window after the tests, with the limits in `app.json`. Two probes for one thing would drift apart, so Calculator takes the shared one for what every program has: hover, press, start, idle time, size and private memory. The shared probe never carries out a button, so the time until a digit stands in the readout or an operator has its ring, and what 1,000 real actions leave behind, stay in the project's own test. That commit also draws faster and has the redrawn symbols that Heliograph request 1797993871006967-a0a522 names. This is request 1798015428731101-ea4f84.

**Phase:** 2
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; other programs that keep the processor busy; a program that never ships and is built beside the one that does; the capture program writes only into the folder it is given, never over a file and never through a link.

**Build order:**

1. Pin the SDK and mark what never ships. Done when: the build passes with it.
2. Hold the shared limits. Done when: a build over a limit stops.
3. Take away what the own probe measures twice. Done when: each number has one owner.

- [x] Pin SDK 8a4589b7 or a newer commit with a green Build in `sdk.json`. Done when: every test passes with it and `python3 tools/check_native.py Standard inactive-window` finds no difference from the design. Cheaper substitute: the old commit.
- [x] Mark `Calculator-capture` and `standard-tests` as `NOT_SHIPPED` in `CMakeLists.txt`. Done when: `Calculator.exe` is the only window that `app.json` has to describe. Cheaper substitute: limits for the test programs.
- [x] Write all limits in `app.json`, none above what every program holds. Done when: `app_build.py` prints the measured numbers, a program with a planted wait of 80 ms in `calculator_paint` stops it with the number and the limit, `file_kb` and `private_kb` are the number measured when the limit is set plus a tenth, a later growth of the program raises neither, because a limit is the operator's to raise, each set one below the measured number stops it too, and a computer too busy to be measured stops it with that reason, by `too_busy` in the pinned SDK's `tools/program_limits.py`, which its own test shows, and the place in `tools/app_build.py` that ends with it. Cheaper substitute: numbers nobody measures.
- [x] Keep only digits, operators and what sums leave behind in `tests/test_limits.py`, `tests/limits_probe.py`, `tests/limits.json` and `tests/limit_faults.c`. Done when: no number has a limit in both places, a late readout, an operator without its ring, a wrong sum, a leak of each kind, a program that never shows its keys and one that stops answering still fail, and `docs/performance.md` names both and keeps the numbers of §29 with their commits. Cheaper substitute: both probes whole.
- [x] Take a picture at any scale in `src/capture.c` with `--scale`, alone and into a folder that is there, as the SDK's `tools/program_pages.py` asks. Done when: `tests/test_window.py` finds the size at every step from 100 to 500 percent, keys in their place and digits that are drawn and not stretched at 200, and the same bytes as before at 100; a scale below 100, above 500, between the steps of 25 percent or not a number is refused, and so is a file that is there, which keeps its bytes; and `tests/test_store.py` finds nothing left but the empty lock file after a full disk or a refused name, a whole picture at the next try, also after a run that was cut off, no picture while another program holds the lock file and a whole one once it lets go, the bytes that somebody else wrote into that file as they were, no picture through a link anywhere on the way, a refused drive without a folder, and a folder that nobody can take away while the picture is written. Cheaper substitute: the design's pictures.
- [x] Commit: `calculator: the SDK's shared limits`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and prints every limit's number, and `IMPOSSIBLE_BUILD=$PWD/build/linux python3 -m unittest tests.test_window tests.test_limits` exits 0.

> **Verified:** 2026-12-23 | §31 | 5fb8eb1375fc269a354352de10cabfcffbaf2d2a
> **Review:** `docs/reviews/d01-t02-s31.json`

## 32. Per-entry memory arithmetic

> **Started:** 2026-12-26T09:58Z

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T09:53Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s32-chain1.md`.

Windows Calculator offers direct `M+` and `M−` actions on each saved memory entry. Because `design/SPEC.md` and `design/calculator.html` do not currently show per-entry arithmetic buttons, adding visible controls follows the design decision below.

**Phase:** 99
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "History and memory" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** update a specific saved memory value directly without recalling it first.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK on the single UI thread; mixed DPI from 100 to 300 percent and Windows larger text scaling; pointer, pen, touch long-press, and keyboard events in any order; Light, Dark, and all four High Contrast themes; Standard (including entering with fractional places, pending binary ops, and unfinished `after_op` expressions), Scientific (finished, unfinished, and incomplete/invalid expressions), and Programmer (signed/unsigned word widths) active operands; error-state disabling and refusal; empty-list and invalid-index refusal; overflow (`CALC_OVERFLOW`) and `CALC_MEMORY` allocation failure during snapshot, formatting, arithmetic, and undo; concurrent list mutations guarded by monotonic `list_gen` and per-entry identity/generation tracking across full-capacity eviction; persistence save failures (locked file, full disk, interrupted save) and restart recovery of updated and undone memory entries (exact values, order, and `places`, with file-store round-trip and failed-save retry owned by `D01 T02 §22`); and exact `Ctrl+Z` rollback of value and decimal precision (`places`) with zero leaked bytes (`calc_live_bytes() == 0`).

**Corrected 2026-12-26 (after plan review chain 1):** Folded all 11 findings from `docs/reviews/01-calculator/D01-T02-s32-chain1.md`: (F1, P1) `std_memory_at` checks `if (s->after_op) return CALC_UNFINISHED;` before mutating anything (matching `engine/standard.c:439-442`), preserving calculation, memory, `gen`, and previous `pane->undo`, tested for both `MEM_ADD` and `MEM_SUBTRACT` before and after entering the second operand. (F2, P1) `Memory` gains `uint64_t ids[MEMORY_LIMIT]; uint64_t entry_gen[MEMORY_LIMIT]; uint64_t next_id;` plus `memory_id`, `memory_entry_gen`, and `memory_find_id` in `engine/memory.h`/`.c`; `PaneUndo` (`is_replace = true`) stores `target_id` and post-update `expected_entry_gen`; `side_pane_undo` finds the target with `memory_find_id` and verifies `memory_entry_gen == expected_entry_gen`, clearing stale undo with `"Could not undo"` if the entry was evicted, removed, cleared (`MC` then `MS`), or subsequently overwritten, while retaining undo on `CALC_MEMORY`; tested at full 100-entry capacity + `MS` eviction, duplicate values, `MC` + `MS`, and intervening arithmetic. (F3, P1) `std_memory_at` completes all fallible preparation (`value`, `store`, `t.n.entering = false`, `refresh(&t)`, operand `apply`) before calling `memory_update_at`, abandoning temp fields on any error so neither `*s`, `s->memory`, nor `m->gen` changes; tested by injecting `calc_fail_after(k)` across every allocation. (F4, P1) When `pane->has_focus && pane->focus_part > PANE_PART_ENTRY`, pointer hover over another row updates hover highlight only and preserves `pane->actions_index = pane->focus_index` so the focused button stays visible; `handle_pane_key` checks `pane->actions_index == pane->focus_index` before executing any `PANE_PART_ACTION_*`; clicking another row clears `pane->has_focus`; tested for mixed pointer+keyboard input, focus loss, and list mutations before activation. (F5, P2) `memory_entry_arith` calls `clear_pane_undo(&pane->undo)` only after success before assigning `pane->undo = next_undo` and frees temporary Programmer `Num` on every path; tested across repeated replacements and cross-operation (`Remove` -> `M+` -> `M−` -> `Ctrl+Z`) undo ownership with `calc_live_bytes() == 0`. (F6, P2) Persistence round-trip and failed-save retry tests are assigned to `D01 T02 §22`, with an engine `store_encode`/`store_decode` round-trip test added in `tests/engine_tests.c`. (F7, P2) Whenever actions are revealed by touch long-press (`side_pane_tick`), keyboard focus/navigation (`side_pane_traverse`, `handle_pane_key`), or scale/DPI/layout changes (`side_pane_on_env_change`, `side_pane_sync_layout`), call `ensure_height_cache` and `scroll_entry_into_view(window, pane->actions_index)`; tested on the bottom visible row, wrapped multi-line values, docked and overlay panes, `text_scale = 200`, and hit rectangles inside `pane->list_rect`. (F8, P2) Checkpoint requires both `"Memory pane"` and `"Memory actions"`; `standard-tests` separately asserts scaled layout, zero clipping, focus ring, disabled rendering, and hit testing at 100, 125, 150, 200, 250, and 300 percent DPI and all four Windows High Contrast themes, plus live theme, scale, and focus changes during an active press. (F9, P2) `standard-tests` asserts exact numeric results and unchanged surrounding entries across Standard (fractional entry, pending op, negative), Scientific (finished, unfinished valid, incomplete/invalid asserting exact refusal reason), and Programmer (signed/unsigned `BYTE`/`WORD`/`DWORD`/`QWORD`, negative word subtraction, error refusal), plus duplicate rows and `Copy`, `Remove`, and recall after arithmetic. (F10, P3) Standardized on `MEM_SUBTRACT` and implemented `memory_update_at` as a thin validated wrapper reusing `memory_write_places`. (F11, P3) Repeated `Enter`/`Space` keeps the selected `M+`/`M−` action visibly focused and scrolled into view after each update, announces the updated formatted value once via `im_host_announce`, documents `Ctrl+Z` undo in `docs/guide/keys.md`, and assigns row-specific UIA names, announcements, and disabled reasons to `D01 T02 §23`.

**Corrected 2026-12-26 (after v2 plan review):** Folded all 10 findings from `docs/reviews/01-calculator/D01-T02-s32.md` (`Candidate: 3f5e4dc418b218767812fe0ba5300ed34cb802e1`): (V1, P1) `SidePane` tracks `uint64_t focus_entry_id;` alongside `focus_index` whenever `pane->tab == PANE_TAB_MEMORY && pane->focus_part >= PANE_PART_ENTRY`; `side_pane_on_list_mutation` relocates `focus_index`/`actions_index` by `memory_find_id` (or cancels focus/actions cleanly to the tab/remaining row if the entry vanished), and `handle_pane_key` re-checks `memory_find_id(a->calc.memory, pane->focus_entry_id) == pane->focus_index` before executing any `PANE_PART_ACTION_*`; tested through real `Ctrl+M` prepend, duplicate values, and full-capacity eviction. (V2, P1) `SidePane` adds `bool last_action_was_memory;` (cleared when the user performs a subsequent calculator edit/entry/mode-switch or `side_pane_undo`), and `src/standard.c:870-872` lets `Ctrl+Z` invoke `side_pane_undo` whenever `a->pane.open && (a->pane.has_focus || a->pane.last_action_was_memory || ...)` so pointer/touch `M+`/`M−` undo wins over Scientific/Programmer undo immediately afterward, then returns `Ctrl+Z` ownership to calculator editing on the next edit; tested with competing Scientific and Programmer undo stacks. (V3, P1) Standard precision handoff computes `uint8_t op_places` from `a->calc.entry` fractional digits when `a->calc.entering` else `a->places` (clamped to `NUM_SHOWN_DIGITS`), passes `op_places` to `std_memory_at`, which preserves `max(target_places, op_places)` in `Memory.places[index]` via `memory_update_at`, and updates `a->places = op_places` + readout refresh only on `CALC_OK`; tested with `1.200` added to a saved integer, repeated actions, undo, and `store_encode`/`store_decode`. (V4, P1) `memory_update_at` and `memory_replace_at` explicitly require `m->count > 0 && memory_get(m, index) != NULL` (never delegating empty index 0 to `memory_write_places`'s prepend branch), returning `CALC_INVALID` with unchanged contents, `gen`, `entry_gen`, and prior undo; tested for empty index 0, negative index, and `index == count`. (V5, P2) Use actual `engine/store.h` APIs `store_encode` and `store_decode` in `tests/engine_tests.c` (asserting exact decoded values, order, `places`, and subsequent arithmetic on decoded entries), leaving file failures and restart tests with `D01 T02 §22`. (V6, P2) `memory_entry_arith` checks `calculator_format_value` succeeds before announcing (on failure emits a non-empty fallback notice and preserves recoverable state/undo/retry), and tests sweep `calc_fail_after(k)` across both the UI arithmetic path and `side_pane_undo` asserting display, announcement, `gen`, `entry_gen`, prior undo, and `calc_live_bytes() == 0`. (V7, P2) `Look` in `src/standard.c:495-510` tracks `bool pane_arith_disabled = pane_memory_arith_disabled(a);` so `ask()` invalidates the open pane whenever arithmetic-disabled state toggles (e.g. entering/recovering from a Scientific error via keyboard), keeping Copy and Remove enabled; verified by comparing partial redraws against whole frames. (V8, P2) `**Test checkpoint:**` adds focused redraw verification (`tests.test_engine.Engine.test_redraw` or targeted `--redraw-light`/`--redraw-dark`/`--redraw-contrast` cases covering Memory action reveal, focus movement, arithmetic, undo, and disabled-state transitions) failing when an action is erased or left stale. (V9, P2) `scroll_entry_into_view` accepts an optional target sub-rect (`action_rect`) so when a wrapped entry is taller than the viewport it scrolls the focused action strip bottom directly into view in both directions; tested in a short overlay pane with `text_scale = 200`. (V10, P3) Test a keyboard-only sequence updating multiple saved rows without recalling values or returning to the keypad, preserving the selected `M+`/`M−` action across `Up`/`Down` row navigation, reversing the last update with one `Ctrl+Z`, and ignoring held-key autorepeat on `Enter`/`Space`/`Ctrl+Z`.

> **Deferred:** Persistence round-trip and failed-save retry tests for per-entry memory arithmetic and Ctrl+Z undo -> XREF: D01 T02 §22
> **Deferred:** Row-specific UIA accessible names, changed-value announcements, and disabled reasons for per-entry memory arithmetic -> XREF: D01 T02 §23

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.

**Corrected 2026-12-26:** Contract grounded against `engine/memory.h`, `engine/memory.c`, `engine/standard.h`, `engine/standard.c`, `engine/expr.h`, `engine/expr.c`, `src/side_pane.h`, `src/side_pane.c`, `src/capture.c`, `design/SPEC.md`, and `design/calculator.html`: (1) Design geometry: `Memory actions` state showing a 4-button right-aligned strip below the memory value (`4 px` below, `4 px` gaps, `8 px` bottom padding) with four `32 x 32` DIP subtle buttons (`M+`, `M−`, `Copy`, `Remove`; `12 px` Semibold `M+`/`M−`, `16 px` SDK `Copy`/`Delete` icons), keeping the value at full row width (`207 DIP` in the `240 DIP` pane); `M+`/`M−` disabled in error states. (2) Engine APIs: `memory_update_at` and `memory_replace_at` in `engine/memory.h`/`.c`; `std_memory_at` in `engine/standard.h`/`.c`; `sci_memory_at` in `engine/expr.h`/`.c` (atomic on overflow, invalid index, empty list, error state, and `CALC_MEMORY`). (3) UI symbols: `PANE_PART_ACTION_ADD`, `PANE_PART_ACTION_SUB`, and `is_replace` (`PaneUndo`) in `src/side_pane.h`/`.c` (keeping `PANE_PART_ENTRY` before all action parts); `memory_entry_arith`, `pane_memory_arith_disabled`, `memory_action_size`, `action_rects_memory`, and `side_pane_undo` replace rollback in `src/side_pane.c`; `--design-state memory-actions` in `src/capture.c`. (4) Tests: `tests/engine_tests.c` and `tests/standard_tests.c` covering all modes, error-state disabled refusal, overflow/`CALC_MEMORY` rollback, `list_gen` stale-release cancellation, touch long-press, keyboard traversal (`Left`/`Right`/`Enter`/`Space`/`Escape`), History tab unchanged, `Ctrl+Z` rollback including after intervening `MS`, 100 to 300 percent DPI + `text_scale = 200` + Light/Dark/High Contrast, and `calc_live_bytes() == 0`.

**Build order:**

1. Approve the per-entry memory action layout in `design/`. Done when: `design/SPEC.md`, `design/calculator.html`, frames and `design/layout.json` specify `M+` and `M−` placement, sizing and states.
2. Add per-entry arithmetic handling in `engine/memory.h` and `engine/memory.c`. Done when: `MEM_ADD` and `MEM_SUBTRACT` update the targeted index with exact arithmetic, per-entry decimal precision, and unchanged state on overflow or allocation failure.
3. Wire `M+` and `M−` controls in `src/side_pane.c` with mutation-gen guarding and `Ctrl+Z` undo. Done when: hover, keyboard focus, touch long-press and `Ctrl+Z` undo work without obscuring values or firing stale actions.
4. Verify frames and tests. Done when: `check_native.py` and `standard-tests` pass in both themes and across 100 to 300 percent scaling.

- [x] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` per Oliver Grant's design decision (`1798278062216699-f9183d`) with per-entry `M+` and `M−` controls, hit targets at least 32 DIP high, and Light, Dark and High Contrast states. Done when: `design/check_design.py`, `scripts/design-lint.py`, and the Claude Opus visual judge (`docs/design-check-prompt.md`) pass (`DESIGN: clean`) on the updated design frames. Cheaper substitute: adding unapproved buttons directly in `src/side_pane.c`. Source: `docs/reviews/01-calculator/D01-T02-s15.md` gap 11.
- [x] Extend `engine/memory.h` and `engine/memory.c` (`memory_update_at`, `memory_replace_at`), `engine/standard.h`/`.c` (`std_memory_at`), and `engine/expr.h`/`.c` (`sci_memory_at`) to support exact per-entry `MEM_ADD` and `MEM_SUBTRACT` operations at any valid index while preserving list order, per-entry decimal precision (`places`), and monotonic generation updates, refusing overflow or allocation failure atomically. Done when: `engine-tests` proves add, subtract, duplicate indices, overflow, and allocation failure leave other entries untouched. Cheaper substitute: modifying only index 0 via `MR`/`M+`.
- [x] Add per-entry `M+` and `M−` controls and keyboard actions in `src/side_pane.c` using the existing hover, focus, and touch long-press action strip, guarded by the monotonic list-mutation generation counter, and extending `PaneUndo` so `Ctrl+Z` restores the prior value and precision. Done when: `standard-tests` proves live click, keyboard, long-press, stale-release cancellation, error-state refusal, and `Ctrl+Z` rollback on targeted memory rows. Cheaper substitute: omitting undo or mutation-generation guards.
- [x] Capture and verify `Memory pane` and `Memory actions` frames and behavioral checks across 100 to 300 percent scaling and Light, Dark, and High Contrast themes. Done when: `python3 tools/check_native.py "Memory pane" "Memory actions" --below-title` exits 0, the Claude Opus visual judge returns `DESIGN: clean` on the native PNGs, and `standard-tests` verifies values remain unobscured and targets stay at least 32 DIP high. Cheaper substitute: checking 100 percent Light only.
- [x] Commit: `calculator: per-entry memory arithmetic`

**Test checkpoint:** Build fresh binaries with `bosun run -- python3 ../SDK/tools/app_build.py . --no-test`, run `python3 design/check_design.py`, `python3 scripts/design-lint.py`, and `python3 tools/check_native.py "Memory pane" "Memory actions" --below-title`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_engine tests.test_engine.Engine.test_standard tests.test_surface tests.test_check_design tests.test_public -v`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_redraw -v`, and run `python3 scripts/todo-graph.py validate`.

> **Verified:** 2026-12-26 | §32 | 24c3d79b2ba0fd7c6bf78cec39b50248dc1b6e09
> **Review:** `docs/reviews/d01-t02-s32.json`

## 33. Scientific live preview

> **Started:** 2026-12-26T14:16Z

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T14:06Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s33-chain2.md`.

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T13:54Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s33-chain1.md`.

Qalculate! evaluates expressions while typing, whereas `design/SPEC.md` only shows a final result after Equals. Adding an optional live preview row follows the design direction below.

**Phase:** 99
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/scientific-light.png`, `design/frames/scientific-dark.png`, `design/layout.json`.
**Job:** preview the result of a valid unfinished Scientific expression before pressing Equals.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK on the single UI thread; mixed DPI from 100 to 300 percent and live Windows larger text scaling through 225 percent (matching `tests/standard_tests.c:2519-2529`); Light, Dark, and all four High Contrast themes; pointer, pen (`IM_POINTER_KIND_PEN`), touch, and keyboard input (typing, function buttons, `Backspace`/`Delete`/`CE`/`C`, caret movement, undo/redo, recall, `DEG`/`RAD` toggle, grouping toggle, number-format changes); hostile/untrusted external clipboard paste expressions (`src/clipboard.c:503-533`); slow, deeply nested, large-exponent, large-factorial, and large-radian expressions bounded cooperatively inside pure C `engine/` (zero syscalls, zero floating point) via proposed `CalcAbort` (`allocs`/`max_allocs`/`steps`/`max_steps`/`should_abort`/`ctx`/`aborted`), proposed `Parser.ops`/`Parser.max_ops` (`SciPreviewBudget.max_ops`), and mandatory production 80 ms UI deadline callback (`im_host_now_ms`) across evaluation, expensive inner arithmetic loops, and formatting within the 100 ms budget; `CALC_MEMORY` allocation failures during preview evaluation, formatting, or state/cache replacement (if allocating) with zero state mutation (`text`, `length`, `caret`, `error`, `error_pos`, `has_error_pos`, `angle`, `ans`, `prev_ans`, `has_prev_ans`, `prev_angle`, `finished`, `display`, borrowed `History`/`Memory`, and both undo/redo stacks unchanged), pre-preview `calc_live_bytes()` baseline equality after caller `num_free(out_val)`, and zero bytes only after full teardown; partial-redraw consistency (`test_redraw`); and malformed/truncated/duplicate-tag persisted preferences (proposed `EXT_LIVE_PREVIEW` in `engine/store.c`), with interrupted writes, full disks, and sharing violations on settings save owned by `D01 T02 §22`, interactive `Settings` switch UI (including keyboard operation and accessible switch state) owned by `D01 T02 §20`, and UIA screen-reader announcements owned by `D01 T02 §23`.

> **Deferred:** Interactive Settings page switch UI for Live preview (including keyboard operation and accessible switch state) -> XREF: D01 T02 §20
> **Deferred:** File-store restart persistence, interrupted writes, full disks, sharing violations, and failed-save retry tests for Live preview -> XREF: D01 T02 §22
> **Deferred:** Screen-reader UIA announcements for Scientific live preview -> XREF: D01 T02 §23

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.

**Corrected 2026-12-26:** Folded all 13 findings from `docs/reviews/01-calculator/D01-T02-s33-chain2.md` (`6317731`) and distinguished existing interfaces from proposed additions: (1) Design (`design/SPEC.md`, `design/calculator.html`, `design/frames/`, `design/layout.json`): reuse the existing 24 px secondary `.expr` line above the main expression (`15 px` Regular, right-aligned, `--TextFillColorSecondary` / `c->dim`, `tnum`, zero new colour, zero new row, zero moved keys) to display `= <preview>` while editing a valid unfinished non-literal expression with `live_preview` enabled (suppressing bare literals `[−-]?([0-9]+(\.[0-9]*)?|\.[0-9]+)`, empty, finished, errored, incomplete, invalid, arithmetic-error, budget-aborted, and disabled states); make `design/calculator.html` interactive with `S.preview = true`, `sciPreview()` updating on real editing, `DEG`/`RAD`, and `Settings` `Live preview` switch events (preserving unfinished `S.sci`/`S.done` across `Settings` navigation and verifying card reachability at 360 px width); add `.res.editing::after` 2 px accent caret and `Scientific preview` state (`sin(30)+√(16)×2^3` in DEG while editing showing `= 32.5` above) keeping existing `Scientific` finished state unchanged; add `Live preview` toggle card under `Numbers` in `Settings`; pass `design/check_design.py`, `scripts/design-lint.py`, and the Claude Opus visual judge (`DESIGN: clean` reserved solely for the visual judge; exit 0 for executable checks). (2) Engine (existing: `engine/big.h`, `engine/big.c`, `engine/expr.h`, `engine/expr.c`, `engine/store.h`, `engine/store.c`; proposed additions marked NEW): pure C, zero syscalls, zero floating point; add NEW `CALC_ABORTED`, NEW `CalcAbort` (`allocs`, `max_allocs`, `steps`, `max_steps`, `should_abort`, `ctx`, `aborted`), NEW scoped `calc_set_abort`, and NEW `calc_should_abort()` checked outside `accounting` lock in `alloc()`, `calc_alloc()`, `big_mul`, `divmod_knuth`, `big_pow10`, `big_pow`, `big_gcd`, `big_iroot`, `big_to_decimal`, and `big_from_decimal` (orthogonal to `calc_fail_allocation`); add NEW `SciPreviewStatus`, NEW `SciPreviewBudget` (`SCI_PREVIEW_MAX_OPS = 128`, `SCI_PREVIEW_MAX_ALLOCS = 8000`, `SCI_PREVIEW_MAX_STEPS = 4000`, `should_abort`, `ctx`), NEW `Parser.ops`/`Parser.max_ops` in `engine/expr.c` enforcing `SciPreviewBudget.max_ops` (tested with small configurable values), and NEW `sci_preview(const Scientific *s, const SciPreviewBudget *budget, char *out, size_t cap, Num *out_val)` taking `const Scientific *s`, auto-closing open brackets in stack buffer `closed[SCI_MAX_EXPRESSION + 1]` (returning `PREVIEW_INCOMPLETE` if closing parens exceed `SCI_MAX_EXPRESSION`), running `num_to_text` inside the same `CalcAbort` scope, always restoring the previous `CalcAbort *`, zeroing `out` and `*out_val` on every non-`PREVIEW_OK` exit (caller owns `*out_val` and calls `num_free()` on `PREVIEW_OK` before checking `calc_live_bytes()` baseline equality; zero bytes only after teardown), and distinguishing `PREVIEW_BUDGET` (`CALC_ABORTED`/`ab.aborted`) from `PREVIEW_MEMORY` (`CALC_MEMORY`); add NEW `Store.live_preview` (default `true` in `store_new`) and NEW append-only `EXT_LIVE_PREVIEW` (`0x53434C50u`) emitted only when `!s->live_preview` (explicit `true` canonicalizes to absent-tag default on re-encode), validated for `!seen && length == 1 && byte <= 1`, excluded from both unknown-extension paths (encode validation and decode copy), and preserving unrelated unknown extensions byte-for-byte. (3) UI (existing: `src/standard.h`, `src/standard.c`, `src/scientific.c`, `src/paint.c`, `src/window.c`, `src/capture.c`, `docs/guide/keys.md`; proposed additions marked NEW): add NEW `live_preview` (default `true` in `calculator_init`), NEW `calculator_set_live_preview(im_window *window, bool enabled)`, NEW `calculator_effective_format(const Calculator *a)`, NEW common `calculator_set_grouping(im_window *window, bool grouping)` (refreshing Standard, Scientific preview and Equals, Programmer, and side pane; `programmer_set_grouping` delegates), NEW symmetric `scientific_to_store(const Calculator *a, Store *s)` and `scientific_from_store(Calculator *a, const Store *s)`, and NEW `sci_preview_evals`; in `scientific_present(a)` editing branch, unconditionally clear `a->expression[0] = 0`, `a->preview_scroll = 0`, `a->preview_overflow = 0`, and `a->preview_show_leading = false` before evaluating, ALWAYS install the mandatory 80 ms `im_host_now_ms(&a->host)` deadline callback in `SciPreviewBudget`, format the already-returned `raw` text with zero-allocation `calculator_format_text(&fmt, raw, ...)` (never calling `calculator_format_value` or a second `num_to_text`), compute up-to-date `a->expression` even while `a->notice != NULL` (so `DEG`/`RAD`, `IM_NUMBER_FORMAT_CHANGED`, and disable/re-enable restore immediately on notice expiry, cancellation, or timer-scheduling failure), and skip `scientific_present` on pure caret movement (zero re-evals); store preview in fixed `a->expression` buffer (zero heap allocation for cache); refresh `scientific_present` on `PAGE_ACTION` (`DEG`/`RAD`), `IM_NUMBER_FORMAT_CHANGED`, and `calculator_set_grouping`; decouple preview scrolling (`preview_scroll`, `preview_overflow`, `preview_show_leading`, `preview_dragging`, `preview_drag_start_x`, `preview_drag_start_scroll`) from `a->scroll`/`a->expression_overflow`, shrink long results by whole pixels from `15` (scaled by `text_scale`, capped to `expr_rect.h`) down to `11` DIP, default clipped results to leading `=`, sign, and most significant digits with a 2 px accent rail, and when `!finished && !error && preview_overflow > 0` assign a non-overlapping `32 DIP` `EXPR_ROW` hit target (`standard_top..standard_top+32`, shifting `RESULT` hit target to `standard_top+32..154` with zero visual change and zero moved keys) supporting mouse, touch, and pen tap (left half toward leading, right half toward trailing) and horizontal drag panning plus keyboard `Ctrl+Shift+Left`/`Right`/`Home`/`End` without changing `a->focus`, `a->sci.caret`, `a->scroll`, undo/redo, or `a->sci_preview_evals`; observe `live_preview`, `preview_scroll`, `preview_overflow`, and `preview_show_leading` in `Look`/`ask()`; sync `pages[SETTINGS_PAGE].height` in `src/window.c` to `design/layout.json`; add `scientific-preview` to both `state_name()` and `capture()` in `src/capture.c` asserting `!finished && !error && angle == ANGLE_DEG && live_preview && txt_eq(a->expression, "= 32.5")` plus painted caret presence before saving. (4) Verification: table-driven Equals compatibility tests with independent expected values and `SciPreviewStatus` per row (auto-close, insufficient closing space at `SCI_MAX_EXPRESSION`, `SCI_MAX_DEPTH` boundaries, precedence, implicit multiplication, functions, domain errors, `ans` including reopened `prev_ans`, `Ctrl+K` pi, regional entry, paste, recall, undo/redo, single Equals history commit, unchanged state on refusals, immediate correction recovery, zero preview undo/history/memory entries); deterministic `Parser.max_ops`, `max_allocs`, `max_steps`, and `should_abort` tests across inner loops and formatting plus large factorial/exponent/radian cases followed by responsive editing and `Equals`; `calc_fail_allocation` OOM sweeps through evaluation and formatting (and replacement if allocating) asserting `num_free(out_val)` baseline equality, abort-context restoration on every exit, and complete `Scientific`/collection/undo-stack equality; `Calculator -> scientific_to_store -> store_encode -> store_decode -> fresh Calculator -> scientific_from_store` lifecycle tests for `false`, `true`, and absent-tag default, plus resealed (`seal_store`) malformed length/Boolean/duplicate-tag fixtures separately from truncated files (`STORE_DAMAGED`, `*out == NULL`), encode-side rejection of `EXT_LIVE_PREVIEW` as unknown extension, canonicalization of explicit `true`, and repeated round-trips preserving unrelated extensions byte-for-byte; `calculator_set_grouping` on-off-on with regional digits on preview and Equals; both `COPIED` and `COPY_FAILED` notice expiry/cancellation/schedule-failure restoration and disable-while-covered; 4 High Contrast palettes + live DPI `96..288` + live `text_scale` `100`/`200`/`225` + pen input on 32 DIP clipped preview hit target; NEW `scientific_live_preview_redraw_check` in `partial_redraw` comparing partial vs full frames across appearance, value change, equal-length edit, disappearance, recovery, clipped scroll, disable/re-enable, `DEG`/`RAD`, regional format, grouping toggle, notice show/expiry, and `Equals`; repeatable 10-expression corpus measuring input-event-to-painted-pixel latency (`< 100 ms` worst-case, reporting median vs Qalculate!, zero extra keystrokes, stationary keys, zero caret/scroll re-evals, uninterrupted caret/error visibility); interactive HTML Playwright test preserving unfinished Scientific expression across Settings navigation; real `check_design.py` comparator negative tests independently rejecting erased/displaced `= 32.5` and erased/displaced caret; `tools/check_native.py "Scientific" "Scientific preview" --below-title` (exit 0); and Claude Opus native visual judge (`DESIGN: clean`).

**Corrected 2026-12-26 (Chain 3 plan-review final 4 findings, `replan_cap = 2` spent):** Folded without altering `**Threat model:**`: (a) Finding 1 (`§20`, `§22`, `§33`): native off/on and restart tests assert the rendered preview result, surviving unfinished expression and caret across page switches, unchanged non-Scientific displays, keyboard switch operation plus accessible checked state (`§20`), and identical assertions after `§22`'s successful save retry; (b) Finding 2 (`§33`): independent native assertions verify preview presence, palette colours, readable bounds, caret visibility, stationary keys, and reachable leading/trailing digits after live DPI (`96..288`) and text-scale (`100`/`200`/`225`) changes in all four High Contrast palettes (independent of partial-vs-full equality); (c) Finding 3 (`§33`): Playwright interactive HTML test in `tests/test_check_design.py` drives real editing, suppression, correction, `DEG`/`RAD`, and Settings `Live preview` off/on switch events with independent expected preview text or absence after every transition, asserting the unfinished expression and caret survive Settings navigation; (d) Finding 4 (`§33`): test both scheduling-failure paths separately (`clip_notice_keep` retaining `COPY_FAILED` vs ordinary scheduling failure clearing the notice), asserting the latest underlying value while covered and the first uncovered painted value for both `COPIED` and `COPY_FAILED` after angle, regional-format, and disable changes.

**Build order:**

1. Approve the optional preview layout in `design/`. Done when: `design/SPEC.md`, `design/calculator.html`, frames, and `design/layout.json` specify preview placement, typography, states, and Settings toggle.
2. Add bounded non-mutating preview evaluation in `engine/expr.h` and `engine/expr.c`. Done when: `engine-tests` proves preview evaluation never mutates `s->ans`, `s->history`, or `s->error` and aborts cleanly under budget.
3. Render the preview in `src/scientific.c` gated by the approved setting. Done when: ordinary expressions update within 100 ms and `check_native.py "Scientific" "Scientific preview"` passes in both themes.

- [x] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/`, and `design/layout.json` per Oliver Grant's design decision (`1798278062216699-f9183d`) with interactive `sciPreview()`, `.res.editing::after` caret, `Scientific preview` state (`= 32.5`), and reachable `Live preview` toggle card under `Numbers` in `Settings` preserving unfinished Scientific input across Settings navigation. Done when: `design/check_design.py`, `scripts/design-lint.py`, and the interactive HTML check in `tests/test_check_design.py` exit 0, and Claude Opus visual judge (`docs/design-check-prompt.md`) returns `DESIGN: clean`. Cheaper substitute: static example or adding an unapproved line in `src/scientific.c`. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 4.
- [x] Add NEW `CALC_ABORTED` / `CalcAbort` / `calc_set_abort` / `calc_should_abort` (`engine/big.h`/`.c` including inner loops), NEW bounded non-mutating `sci_preview` (`engine/expr.h`/`.c`, `SciPreviewStatus`, `SciPreviewBudget`, `Parser.ops`/`Parser.max_ops`, formatting inside abort scope, caller `num_free(out_val)` ownership), and NEW append-only `EXT_LIVE_PREVIEW` (`engine/store.h`/`.c`, default `true`, canonicalized absent-tag `true`, corruption/uniqueness checks, excluded from both unknown-extension paths). Done when: `engine-tests` exits 0 covering table-driven Equals compatibility with independent expected values/statuses, inner-loop/`Parser.max_ops`/callback abort tests, OOM sweeps against pre-preview `calc_live_bytes()` baseline, resealed malformed/truncated/duplicate/out-of-range/unknown-extension `EXT_LIVE_PREVIEW` tests, and repeated round-trips. Cheaper substitute: calling `sci_equals` on every keystroke or skipping inner-loop abort guards. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 4.
- [x] Wire NEW `live_preview`, `calculator_set_live_preview`, `calculator_effective_format`, common `calculator_set_grouping`, `scientific_to_store`/`scientific_from_store`, unconditional invalidation before eval, mandatory 80 ms production deadline, zero-alloc `calculator_format_text` reuse, preview evaluation behind notices, zero caret-move re-evals, `DEG`/`RAD` and `IM_NUMBER_FORMAT_CHANGED` refresh, decoupled preview scrolling with non-overlapping 32 DIP editing `EXPR_ROW` hit target (mouse/touch/pen tap + drag, `Ctrl+Shift+Left`/`Right`/`Home`/`End`, `Look` observation), `SETTINGS_PAGE` height, and `scientific-preview` in both `state_name()` and `capture()` across `src/standard.h`, `src/standard.c`, `src/scientific.c`, `src/paint.c`, `src/window.c`, `src/capture.c`, and `docs/guide/keys.md`. Done when: `standard-tests` and `test_redraw` exit 0 proving event-to-painted latency `< 100 ms` over the 10-expression corpus (reporting median vs Qalculate!), `Calculator -> Store -> bytes -> fresh Calculator` round-trips, grouping on-off-on with regional digits, invalidation on equal-length/incomplete/error/OOM transitions, `COPIED`/`COPY_FAILED` expiry/cancel/schedule-failure notice restoration, independent 32-digit preview scrolling at min width and `text_scale = 225` with pen input, exact `Equals` match, zero preview undo/history/memory entries, exact `partial_redraw` across all listed transitions, and baseline `calc_live_bytes()`. Cheaper substitute: unformatted ASCII preview or omitting grouping/redraw/notice invalidation. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 4.
- [x] Capture and verify `Scientific` and `Scientific preview` frames across Light, Dark, and all four High Contrast palettes plus 100 to 300 percent DPI and live `text_scale` 100/200/225, with negative comparator proof independently rejecting erased/displaced `= 32.5` and erased/displaced caret. Done when: `python3 tools/check_native.py "Scientific" "Scientific preview" --below-title` exits 0, Claude Opus native visual judge returns `DESIGN: clean`, and `tests.test_engine.Engine.test_standard`, `tests.test_engine.Engine.test_redraw`, `tests.test_check_design`, and `tests.test_check_native` exit 0. Cheaper substitute: checking Light 100 percent only. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 4.
- [x] Commit: `calculator: scientific live preview`

**Test checkpoint:** Build fresh binaries with `bosun run -- python3 ../SDK/tools/app_build.py . --no-test`, run `python3 design/check_design.py`, `python3 scripts/design-lint.py`, and `python3 tools/check_native.py "Scientific" "Scientific preview" --below-title`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_engine tests.test_engine.Engine.test_standard tests.test_surface tests.test_check_design tests.test_check_native tests.test_public -v`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_redraw -v`, and run `python3 scripts/todo-graph.py validate`.

> **Verified:** 2026-12-26 | §33 | 1011b4b3110f52a489a0ff3d5f5b6a5069240794
> **Review:** `docs/reviews/d01-t02-s33.json`

## 34. Scientific multilevel undo and redo

> **Started:** 2026-12-26T00:16Z

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T00:14Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s34-chain1.md`.

Scientific currently stores one-step undo snapshots for clear, paste, and recall. Ordinary typing, deletion, and multi-step `Ctrl+Z`/`Ctrl+Y` editing recovery need a bounded undo stack.

**Phase:** 99
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK on a single UI thread; untrusted keyboard, regional text, malformed external clipboard, and stored history/memory recall inputs; long expressions up to SCI_MAX_EXPRESSION, repeated edits, page switches, and refused transitions; CALC_MEMORY allocation failures during both ans and prev_ans copies on capture and during undo/redo restoration with populated undo and redo stacks; no filesystem writes (in-memory only); and pane Ctrl+Z, Ctrl+Y, and Ctrl+Shift+Z focus handoff.

**Corrected 2026-12-26:** Verified against `src/standard.h`, `src/scientific.c`, `src/standard.c`, `src/window.c`, `src/clipboard.c`, `src/side_pane.c`, `docs/guide/keys.md`, `tests/standard_tests.c`, and `tests/test_public.py`, folding all 9 findings from `docs/reviews/01-calculator/D01-T02-s34-chain1.md`:
- Data model and error-state fidelity (Finding 4): Add `size_t error_pos;` and `bool has_error_pos;` directly to `SciUndo` in `src/standard.h` so restoration restores exact `text`, `length`, `caret`, `angle`, `ans`, `prev_ans`, `has_prev_ans`, `prev_angle`, `error`, `error_pos`, `has_error_pos`, `finished`, and `display` without invoking an allocating `sci_diagnose_error` call. Replace inline `SciUndo sci_undo;` with a lazily heap-allocated `SciUndoStack *sci_undo;` holding two bounded rings (`undo[SCI_UNDO_CAP]`, `redo[SCI_UNDO_CAP]`, `SCI_UNDO_CAP = 32`, `>= 20`), keeping `Calculator` stack footprint small and guaranteeing `calc_live_bytes() == 0` after `scientific_free_undo`.
- Two-phase transactional API (Findings 1, 2, 4, 5, 7): `scientific_capture_undo(Calculator *a, SciUndo *out)` allocates `a->sci_undo` lazily if null and copies `ans` and `prev_ans` plus all state fields (returning `false` cleanly on `CALC_MEMORY` without touching `a->sci` or existing undo/redo stacks); `scientific_commit_undo(Calculator *a, SciUndo *snap)` is infallible (zero allocation), pushes `*snap` onto `undo` (evicting and freeing only the oldest entry at capacity `32`), and clears/frees `redo`; `scientific_free_snapshot(SciUndo *snap)` frees unused snapshots on no-op or refused mutations without altering existing undo or redo stacks. Both `scientific_restore_undo` and `scientific_restore_redo` capture current state first (aborting atomically with `CALC_MEMORY` notice on OOM while keeping both stacks intact), refresh `a->row` via `calculator_row` when `angle` changes (rolling back cleanly if `calculator_row` fails), and call `scientific_present(a)` (which calls `scientific_fit_scroll(a)` to restore visible caret position in long expressions).
- Page switches (Finding 1): In `src/window.c:calculator_switch`, capture before `sci_recall` on `STANDARD_PAGE -> SCIENTIFIC_PAGE` operand transfer, commit only after `resize_page` succeeds (making transfer reversible and invalidating stale redo), and free the snapshot leaving both stacks intact on rejected switches.
- Reopening finished expressions (Finding 2): In `src/scientific.c:scientific_nav_key` and `scientific_click_expr_row`, distinguish state-changing reopening (`a->sci.finished && a->sci.length`, which calls `sci_reopen` and swaps `ans`/`prev_ans`) and error-clearing navigation (`a->sci.error`) from ordinary caret movement (`!finished && !error`); only state-changing reopen/error-clear captures and commits a reversible snapshot, while ordinary caret movement leaves undo/redo untouched.
- Angle changes (Finding 5): In `src/standard.c:activate`, capture before `sci_set_angle` on `PAGE_ACTION` in `SCIENTIFIC_PAGE`, commit only after `calculator_row` succeeds, and roll back/free snapshot on failure.
- Complete edit-route coverage (Finding 6): In `src/scientific.c:scientific_press` and `scientific_text`, `src/clipboard.c`, and `src/side_pane.c`, capture before every mutating edit (typing, regional digits/decimal, keypad functions, `Ctrl+K` for pi, Backspace, Delete, CE, Clear, Equals, negate, paste, Memory/History recall); commit only when `a->sci` state actually changes (no-op Clear/Backspace, `CALC_OVERFLOW` max-length refusal, and `MC`/`MS`/`M+`/`M-` free snapshot and leave undo/redo untouched). Restoring Equals via undo/redo never duplicates shared History entries.
- Shortcuts and Qalculate! parity (Finding 9): Wire `Ctrl+Z` (undo) and both `Ctrl+Y` and `Ctrl+Shift+Z` (redo) in `src/scientific.c:scientific_key` and `src/standard.c:calculator_event` (pane `has_focus` keeps `Ctrl+Z` on `side_pane_undo`; unfocused Scientific with non-empty undo runs `scientific_restore_undo`, falling back to `side_pane_undo` when pane is open and Scientific undo is empty; `Ctrl+Y` and `Ctrl+Shift+Z` run `scientific_restore_redo` when `!a->pane.has_focus`, with held/repeat and `skip_text = true` guards). Document `Ctrl+Z`, `Ctrl+Y`, and `Ctrl+Shift+Z` plus pane-focus precedence in `docs/guide/keys.md` and update `tests/test_public.py` (`WINDOW`, `READ`, `TAKES`).
- Test updates and acceptance coverage (Findings 3, 6, 7, 8): Update `tests/standard_tests.c:5512-5522,5612-5643` to capture pre-refusal stack state (counts and top snapshot), assert both undo and redo stacks are unchanged after rejected paste/OOM, and undo through intervening edits (`2+` / `4+4`) to recover `9+9`. Add comprehensive tests covering a 20+ step mixed sequence (typing, regional input, keypad functions, `Ctrl+K` pi, multibyte caret, Backspace/Delete/CE/Clear, Equals without duplicate History, paste, recall, keyboard/pointer reopen and subsequent `ans` use, DEG/RAD toggle and trig result, page switch transfer and rejected switch, max-length refusal, no-op preservation, branching after undo, exact FIFO eviction at `SCI_UNDO_CAP = 32`, OOM failure injection on both `ans` and `prev_ans` copies with populated undo/redo stacks during edit/undo/redo, visible caret scroll recovery in long expressions, pane-focus vs Scientific `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z`, and `calc_live_bytes() == 0`).

**Corrected 2026-12-26:** Plan-review v2 findings 1 through 8 from `docs/reviews/01-calculator/D01-T02-s34.md` (`aa1376c5c9d3ce0bab9b00e5f71c5f5722492121`) folded into this contract without altering `**Threat model:**`:
- v2 Finding 1 (unchanged page transfers): Perform a zero-allocation semantic `scientific_state_equal` check (`scientific_commit_if_changed`) before committing on page switches so identical transfers preserve both undo and redo stacks and keep `tests/standard_tests.c:752-757,2553-2561` byte-stable.
- v2 Finding 2 (clicking error result): Include `scientific_click_result` (`src/scientific.c:563-575`) when `a->sci.error` in the capture/commit transaction, testing diagnostic restoration, redo, and capture failure.
- v2 Finding 3 (atomic History recall angle): Check `calculator_row` return value on Scientific History recall (`src/side_pane.c:1151-1186`); roll back `a->sci` from the captured snapshot via `scientific_restore_snapshot_direct`, notify `calc_error_text(CALC_MEMORY)`, and test displayed angle and trig result across recall, undo, and redo.
- v2 Finding 4 (abandoned first allocation): In `scientific_free_snapshot`, free any newly allocated empty `a->sci_undo` (`!undo_count && !redo_count`) back to `NULL` so rejected first Scientific entry preserves `tests/standard_tests.c:2464-2485` byte equality; test stack-allocation failure and resize refusal after capture.
- v2 Finding 5 (overflow distinction): Distinguish insertion `CALC_OVERFLOW` (no state change, undo/redo untouched) from `Equals` overflow diagnostic (error/caret/display changed, reversible snapshot committed, redo cleared) and test both with populated redo history.
- v2 Finding 6 (shortcut focus and failure matrix): Separately test empty-stack `Ctrl+Z` pane fallback, failed Scientific restoration without pane fallback, focused-pane redo suppression, empty redo, held/repeated keys, and suppression of accompanying text input for `Ctrl+Z`, `Ctrl+Y`, and `Ctrl+Shift+Z`.
- v2 Finding 7 (leak baseline): Assert return to pre-stack `calc_live_bytes()` baseline after `scientific_free_undo` and `0` global live bytes after full calculator teardown.
- v2 Finding 8 (Qalculate! parity): Verify exact one-action undo/redo press counts for compound insertions, function deletions, pastes, and recalls with immediate visible caret recovery in long expressions.

**Build order:**

1. Add a bounded undo/redo stack in `src/scientific.c` holding at least 20 expression and caret snapshots. Done when: typing, deletion, clear, paste, recall, reopen, angle change, and page switch push reversible snapshots and free cleanly on teardown.
2. Wire `Ctrl+Z`, `Ctrl+Y`, and `Ctrl+Shift+Z` in `src/scientific.c` and `src/standard.c` while yielding to focused History/Memory pane undo. Done when: `standard-tests` proves 20-step undo/redo with exact `text`, `caret`, `ans`, `prev_ans`, `has_prev_ans`, `prev_angle`, `angle`, `error`, `error_pos`, `has_error_pos`, `finished`, and `display` restoration.

- [x] Replace the single `SciUndo` slot in `src/standard.h` and `src/scientific.c` with a bounded ring holding at least 20 snapshots, aborting cleanly on `CALC_MEMORY` without discarding existing history. Done when: `standard-tests` proves 20 reversible edits, redo invalidation on new input, and zero live bytes at exit. Cheaper substitute: keeping one-step undo only. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 5.
- [x] Wire `Ctrl+Z` and `Ctrl+Y` in `scientific_key` in `src/scientific.c` so History/Memory pane focus keeps ownership of pane `Ctrl+Z`. Done when: `standard-tests` verifies pane undo wins when the pane has focus and Scientific undo/redo wins otherwise. Cheaper substitute: omitting `Ctrl+Y` redo.
- [x] Commit: `calculator: scientific multilevel undo`

**Test checkpoint:** Build fresh binaries with `cmake --build build/linux --target Calculator Calculator-capture engine-tests store-tests standard-tests`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_standard -v` on Windows/WSL with mandatory non-skipped `OK`, run `python3 -m unittest tests.test_public -v` (all tests `OK`), and run `python3 scripts/todo-graph.py validate`.

> **Verified:** 2026-12-26 | §34 | a60001539119bb4ac40426ee1c3621a5cc21d13b
> **Review:** `docs/reviews/d01-t02-s34.json`

## 35. Busy clipboard async retry

> **Started:** 2026-12-26T03:07Z

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T02:48Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s35-chain2.md`.

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T02:30:47Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s35-chain1.md`.

`src/clipboard.c:123-130` and `src/clipboard.c:209-215` retry busy Windows clipboard calls synchronously up to three times at up to 500 ms each (`../SDK/src/clipboard.c:157-181`), which can block the input thread for up to 1.5 seconds when another application holds the clipboard.

**Phase:** 99
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; UI thread paired with a lazy persistent `ClipWorker` (`impossible/thread.h`) calling non-blocking Tier 2 SDK clipboard helpers (`im_clipboard_sequence`, `im_clipboard_try_set_text_if_seq`, `im_clipboard_try_get_text_bounded`); another program holds the clipboard continuously, publishes new text before attempt 1 or during retries, runs a slow `WM_DESTROYCLIPBOARD` handler during `EmptyClipboard()`, or delays `WM_RENDERFORMAT` past the deadline; hostile or mutated external clipboard contents (valid replacement number during retry, empty clipboard, non-text formats, ASCII control characters, malformed UTF-8, invalid syntax, oversized 2 MB payloads); non-`BUSY` errors (`IM_CLIPBOARD_ERR_LOST`, `IM_CLIPBOARD_ERR_OUT_OF_MEMORY`, `IM_CLIPBOARD_ERR_NO_DATA`, `IM_CLIPBOARD_ERR_CHANGED`, `IM_CLIPBOARD_ERR_CANCELLED`, `IM_CLIPBOARD_ERR_TOO_LARGE`); `CALC_MEMORY` during retry or payload staging; `im_thread_start` and `im_cond_wait_ms` failures; locale and number-format changes (`IM_NUMBER_FORMAT_CHANGED`, matching §13 line 581); user entry, edit, Scientific caret movement, or mode/angle/base/bits/signed changes during pending paste; focus loss or deactivation; explicit `Escape` cancellation; accepted versus rejected page or small-window switch; newer clipboard request superseding an older pending request; and window close or teardown while an external owner is wedged, keeping calculation state and Scientific undo/redo history intact on refusal or cancellation with zero leaked worker threads or bytes.

**Corrected 2026-12-26 (after plan review chain 2):** Add four additive improvements to Impossible SDK via `python3 ../SDK/tools/contribute.py` (never editing `../SDK` directly): (1) `"GetClipboardSequenceNumber"` alphabetically under Tier 2 `"user32.dll"` in `abi/tiers.json`, (2) `IM_CLIPBOARD_ERR_CHANGED = 10` (`"changed"`) and `IM_CLIPBOARD_ERR_CANCELLED = 11` (`"cancelled"`) appended to `enum im_clipboard_error` (keeping `0..9` unchanged), `im_clipboard_sequence()`, and lock-held `im_clipboard_try_set_text_if_seq(owner, utf8, len, expected_seq, cancel_flag)` (`wait_ms = 0`, single `OpenClipboard` attempt, refuses `expected_seq == 0u` with `IM_CLIPBOARD_ERR_INVALID`, checks atomic `cancel_flag` before and under the acquired lock returning `IM_CLIPBOARD_ERR_CANCELLED`, checks `GetClipboardSequenceNumber() == expected_seq` under the acquired lock BEFORE `EmptyClipboard()` returning `IM_CLIPBOARD_ERR_CHANGED` without overwriting intervening publications, and preserves `IM_CLIPBOARD_ERR_LOST`, OOM, and invalid semantics), (3) `im_clipboard_try_get_text_bounded(owner, expected_seq, max_utf8_bytes, buf, cap, out_len, cancel_flag)` (`wait_ms = 0`, checks `cancel_flag` before and under the lock, checks `expected_seq != 0u && seq != expected_seq` under the lock, scans and decodes UTF-16LE directly into caller-owned `buf` with early `IM_CLIPBOARD_ERR_TOO_LARGE` abort and zero SDK heap allocation, eliminating any `im_clipboard_free` vs `calc_free` mismatch), and (4) self-contained Tier 1 `win_announce` wired to `host->announce` in `im_win_host_init` (`src/host.c`, zero dependency on `src/uia.c`, zero Tier 2 imports, returning `IM_HOST_FAILED` on unbound/closed window and raising `UiaRaiseNotificationEvent` when `UiaClientsAreListening()`). In Calculator: on **native Windows** (when host callbacks match defaults saved right after `im_win_host_add_clipboard(&a->host)` at `src/standard.c:939` and `a->clipboard_error == im_clipboard_last_error`), BOTH **copy** and **paste** dispatch single non-blocking attempts onto a lazy persistent `ClipWorker` (`<impossible/thread.h>`, UI waits at most `5 ms`): copy calls `im_clipboard_try_set_text_if_seq(NULL, req_buf, req_len, req_seq, &w->cancel_flag)` passing captured `start_seq` on EVERY attempt including attempt 1 (failing closed immediately with `"Copy failed. Try again."` if `start_seq == 0u`), so slow `WM_DESTROYCLIPBOARD` handlers (`250 ms`) never stall UI input while lock-held `cancel_flag` and `expected_seq` prevent cancelled writes or intervening-publication overwrites; paste calls `im_clipboard_try_get_text_bounded(NULL, req_seq, TEXT_CAP - 1, w->result.buf, TEXT_CAP, &w->result.out_len, &w->cancel_flag)` into a fixed caller-owned buffer inside `ClipWorker` (zero SDK heap alloc); the worker records `w->result.err = im_clipboard_last_error()` immediately on the worker thread into its mutex-protected `ClipWorkerResult` struct. On **injected test doubles**, run the single-threaded frame-timer state machine (`CLIP_RETRY_INTERVAL_MS = 25`, `CLIP_RETRY_BUDGET_MS = 1500`) enforcing the exact same `start_seq != 0u` check on attempt 1 and retries, `now <= deadline_ms`, cancellation, and error notices. **Deadline enforcement:** `clipboard_tick(window, now)` enforces `(int32_t)(now - r->deadline_ms) <= 0` at both copy and paste completion; if `now >= r->deadline_ms` while an attempt is still in-flight (e.g., `WM_RENDERFORMAT` delayed `1800 ms`) or a tick arrives past `deadline_ms`, set `cancel_flag = 1`, bump `gen`, clear `ClipRetry`, discard any late completion silently, emit ONE terminal notice (`"Paste unavailable"` or `"Copy failed. Try again."`), and keep calculation and Scientific undo/redo state intact. **Worker failure and teardown:** `calc_alloc` failure emits `"Out of memory"`; `im_thread_start` failure (tested via injectable `clip_start_thread`) destroys mutex/cond, frees `ClipWorker`, emits failure notice once, and leaks zero handles/bytes; `im_cond_wait_ms` errors other than `IM_STATUS_OK`/`IM_ERR_TIMEOUT` fall back safely to tick polling; `calculator_free` sets `cancel_flag = 1`, signals `stop` without holding any UI lock, waits up to `300 ms` on `done_cv` then joins, destroys, and frees (or calls `im_thread_detach` with `detached = true` self-cleanup if an external owner remains wedged past `300 ms`, never freezing close); atomic `calculator_clip_workers_live()` verifies `0` live worker threads independently of `calc_live_bytes() == 0`. Route `calculator_clipboard`, `calculator_copy_text`, and `calculator_copy_value` (`src/standard.c:292,756`, `src/side_pane.c:1237,1239,1243`, `src/programmer.c:790`, `src/scientific.c:760`) through the same retry state machine. Non-`BUSY` errors never retry. **Cancellation triggers** (silent drop, zero stale notice/announcement, unchanged state and Scientific undo/redo stacks): focus loss or deactivation (`calculator_cancel`, `src/standard.c:364-371`); accepted `calculator_switch` (`src/window.c:223`), with `bool switching_small` deferring `clipboard_cancel(a)` in `calculator_small` (`src/small.c:56-97`) until `hold` and `set_place` commit so rolled-back entry/exit preserves pending retries; locale change (`IM_NUMBER_FORMAT_CHANGED` in `calculator_system_numbers`, `src/standard.c:216`, honoring §13 line 581); explicit `Escape` while pending (precedence: active menu > active pointer press `a->down != NO_CONTROL` > pending clipboard retry > side pane or ordinary `Escape` Clear; preserves operand, sets `held[27] = blocked[27] = skip_text = true`, restores ordinary `Escape` on next press; document in `docs/guide/keys.md` and update `WINDOW['Esc']` and `TAKES` in `tests/test_public.py`); user edit/caret move/mode change during pending paste (while snapshotted pending copy survives typing); newer clipboard request; and `calculator_free`. **Idle-window completion and accessible delivery:** expose `schedule_next` (`src/standard.c:431`) as `calculator_schedule_next` in `src/standard.h` and call it on retry arming (covering direct History/Memory/Programmer menu callers); `calculator_message` (`src/standard.c:247-253`) calls `if (text) im_host_announce(&app->host, text);` and successful paste calls `im_host_announce(&a->host, "Pasted")` once without replacing the expression line (silence during retries and cancellation); `calculator_tick` (`src/standard.c:616-641`) tracks `notice_until`, advances `clipboard_tick(window, now)`, reschedules notice expiry, and calls `app->invalidate(window, 0, 0, app->width, app->height)` on `ask == ALL`. **Executable contention benchmark:** measure Calculator's own dispatch latency (`< 50 ms`), intervening input latency (`< 50 ms`), `0`-repeat automatic recovery across `1.05 s` hold, `Escape` operand preservation, and single real `IUIAutomation5` notification in `tests/clipboard_holder.py` (noting UWP/MSIX Microsoft Windows Calculator cannot run inside non-visible `private_station` and the operator's interactive clipboard is never touched, so no unmeasured cross-product claim is made).

**Corrected 2026-12-26 (after final plan review):** Folded findings 1 to 7 from `docs/reviews/01-calculator/D01-T02-s35.md` (`Candidate: 88d73d4f32d703ae8f7de18ba0666607da2ed388`) and filed finding 8 as `D01 T02 §40` (keeping `**Threat model:**` locked at `88d73d4f32d703ae8f7de18ba0666607da2ed388`): (1) **Irreversible copy commit point:** `im_clipboard_try_set_text_if_seq` adds `bool *out_committed`, staying `false` through `cancel_flag` and `expected_seq` checks before `EmptyClipboard()` and turning `true` once `EmptyClipboard()` succeeds; once committed, `SetClipboardData` always runs and post-clear `IM_CLIPBOARD_ERR_LOST` is never silently discarded even if `Escape` or deadline raced `WM_DESTROYCLIPBOARD`, with actual clipboard readback tests on both sides of `EmptyClipboard()`. (2) **Immutable per-request `ClipJob` ownership:** never share a mutable `cancel_flag` or result buffer across superseding requests; each native attempt allocates an immutable refcounted `ClipJob` (`refs`, monotonic `cancel`, `done`, `expected_seq`, owned `copy_text`, `committed`, worker-local `err`, caller-owned `paste_buf[TEXT_CAP]`); cancelling sets `old_job->cancel = 1` monotonically and drops UI ownership while the new request gets a fresh `ClipJob`, verified with overlapping copy/paste tests carrying distinct payloads and errors. (3) **Bounded native UTF-16LE validation:** add `im_clip_decode_unicodetext_bounded` in SDK `src/clipboard_parse.h` preserving full `GlobalSize`, NUL-terminator, odd-byte, and strict surrogate checks while aborting early with `IM_CLIP_PARSE_TOO_LARGE` and zero SDK heap allocation; test unterminated numeric prefixes, truncated code units, and lone/invalid surrogates in SDK pure tests and isolated native Calculator fixtures proving unchanged calculation and Scientific undo/redo state. (4) **Frame-timer failure recovery:** in `schedule_next` (`src/standard.c:431-451`), when both attempts to arm the frame timer fail while a clipboard request is pending, call `clipboard_on_schedule_failed(w)` to retire/cancel the pending request safely, prevent late application, emit a terminal failure notice plus `im_host_announce`, and permit the next request; test both initial scheduling failure and rescheduling failure mid-retry. (5) **Detached teardown independent lifetime:** `ClipWorker` owns `atomic_int refs` (starts at 2: UI plus worker) and `ClipJob` owns `refs`; `calculator_free` cancels the active job, signals `stop` without holding any UI lock, waits up to `300 ms` on `done_cv`, then calls `im_thread_join` (or `im_thread_detach` if still wedged, retaining handle ownership on join/detach failure); detached worker self-frees `ClipJob` and `ClipWorker` and decrements `g_clip_workers_live` on exit with zero access to freed `Calculator` state; test bounded close while external owner is wedged, then release owner and verify `calculator_clip_workers_live() == 0` and `calc_live_bytes() == 0`. (6) **Complete cancellation matrix:** add distinct executable tests for focus loss, deactivation, `IM_NUMBER_FORMAT_CHANGED`, Scientific caret movement, Programmer base/word-size/signedness change, History recall, explicit `Escape`, accepted and rejected page switches, accepted and rolled-back small-window entry and exit, newer copy/paste superseding older requests, continued calculation after cancellation, typing preserving a pending copy's original snapshot, and an extra completion tick after every cancellation verifying zero stale notice or announcement. (7) **Pin-aware build and `test_clipboard_frames`:** build fresh binaries via `bosun run -- python3 ../SDK/tools/app_build.py . --no-test` and include `tests.test_window.Window.test_clipboard_frames` in the checkpoint.

**Build order:**

1. Add `GetClipboardSequenceNumber` (Tier 2 `abi/tiers.json`), `IM_CLIPBOARD_ERR_CHANGED = 10`, `IM_CLIPBOARD_ERR_CANCELLED = 11`, `im_clipboard_sequence`, lock-held `im_clipboard_try_set_text_if_seq`, bounded `im_clipboard_try_get_text_bounded`, and self-contained Tier 1 `win_announce` (`src/host.c`) to Impossible SDK via `contribute.py` (with docs, `header_cxx.cpp`, `test_host.c`, `test_uia.c` live `IUIAutomation5` listener, and isolated contention tests) and pin the landed SDK commit in `sdk.json`. Done when: SDK CI passes and `sdk.json` points at the commit carrying all additions.
2. Replace both synchronous retry loops in `src/clipboard.c:123-130,209-215` with the unified `ClipWorker` native path (for both copy and paste, passing `start_seq` on attempt 1 and every retry, transferring worker-local `im_clipboard_last_error()`, enforcing `now <= deadline_ms`, handling `im_thread_start`/`im_cond_wait_ms` failures and detach-safe close with `calculator_clip_workers_live()`), the matching test-double `ClipRetry` frame-timer path, deferred `switching_small` cancellation in `src/small.c`, `calculator_schedule_next`, `im_host_announce` on final notice and `"Pasted"`, idle-tick invalidation, full cancellation including `Escape` and `IM_NUMBER_FORMAT_CHANGED`, and `docs/guide/keys.md`. Done when: dispatch and intervening input latency stay under 50 ms across contention, slow `WM_DESTROYCLIPBOARD`, delayed `WM_RENDERFORMAT`, and oversized 2 MB retrieval; intervening publications and cancelled copies never overwrite newer clipboard text; late completions past `deadline_ms` are discarded; Scientific undo/redo stacks stay intact; idle ticks invalidate and expire notices; and `IUIAutomation5` observes one announcement per terminal event.
3. Update `tests/standard_tests.c:3367-3416` (`clipboard_tests`), `:4413-4424` (History copy during error), `:6887-6898` (Programmer busy retry/exhaustion), `:5107-5197` (`clipboard_isolated_tests`), `tests/clipboard_holder.py` (adding real `IUIAutomation5` listener, `250 ms` `WM_DESTROYCLIPBOARD`, `1800 ms` post-deadline `WM_RENDERFORMAT`, and honest contention benchmark metrics), and `tests/test_public.py`. Done when: unit and live isolated-transport suites exit 0 with fresh binaries, non-skipped `OK`, executable Scientific undo/redo checks after async paste success and refusal/cancel/OOM, `calculator_clip_workers_live() == 0`, and `calc_live_bytes() == 0`.

- [x] Contribute `IM_CLIPBOARD_ERR_CHANGED = 10`, `IM_CLIPBOARD_ERR_CANCELLED = 11`, `im_clipboard_sequence`, lock-held `im_clipboard_try_set_text_if_seq`, bounded `im_clipboard_try_get_text_bounded` (`GetClipboardSequenceNumber` in Tier 2 `abi/tiers.json`), and Tier 1 `win_announce` (`src/host.c`) to Impossible SDK via `contribute.py` and pin the landed commit in `sdk.json`. Done when: `sdk.json` references the green SDK commit with non-blocking lock-checked clipboard APIs, zero-alloc bounded getter, native `host->announce`, and passing `test_clipboard_isolated`, `test_host`, and `test_uia`. Cheaper substitute: polling blocking 500 ms SDK calls without lock-held `cancel_flag`/`expected_seq` or returning SDK heap buffers into `calc_free`.
- [x] Replace the synchronous 3x500 ms loops in `src/clipboard.c:123-130,209-215` with the unified `ClipWorker` native path and test-double `ClipRetry` frame-timer path (`CLIP_RETRY_INTERVAL_MS = 25`, `CLIP_RETRY_BUDGET_MS = 1500`, `start_seq` checked on attempt 1 and every retry, worker-local `im_clipboard_last_error()` transfer, `now <= deadline_ms` enforcement on copy and paste, `im_thread_start`/`im_cond_wait_ms` failure recovery, detach-safe close, `calculator_clip_workers_live()`), deferred `switching_small` cancellation (`src/small.c`), `calculator_schedule_next` (`src/standard.c:431`), `im_host_announce` on final notice and `"Pasted"`, idle-tick invalidation (`calculator_tick`), full cancellation (focus loss, deactivation, `IM_NUMBER_FORMAT_CHANGED`, `Escape`, accepted page/small-window switch, edit/caret/mode change during pending paste, newer request, teardown), and `docs/guide/keys.md`. Done when: `standard-tests` proves `< 50 ms` dispatch and intervening input latency, attempt-1 and retry intervening-publication survival, rolled-back small-window preservation, worker failure recovery, delayed-tick and delayed-render deadline discard, `Escape` precedence, non-`BUSY` immediate refusal, `CALC_MEMORY` rollback, idle-window invalidation/expiry, executable Scientific undo/redo behavior, and single accessible announcement. Cheaper substitute: dropping retries, passing `0u` on attempt 1, or leaving `WM_DESTROYCLIPBOARD` blocking on the UI thread. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 6.
- [x] Verify unchanged calculation state, copy-result notices, `< 50 ms` dispatch and intervening input latency across contention, `250 ms` `WM_DESTROYCLIPBOARD`, `1800 ms` post-deadline `WM_RENDERFORMAT`, and 2 MB oversized retrieval, actual tick-driven retry completion, real `IUIAutomation5` notification delivery (and silence on retry/cancel), History/Programmer contention tests (`tests/standard_tests.c:4413-4424,6887-6898`), `calculator_clip_workers_live() == 0`, and `calc_live_bytes() == 0`. Done when: `tests.test_window.Window.test_clipboard_isolated` and `Engine.test_standard` exit 0 with fresh binaries, non-skipped `OK`, separate dispatch versus completion assertions, and recorded executable contention metrics. Cheaper substitute: skipping isolated transport tests, stubbing UIA delivery, or retaining `dt >= 900` synchronous assertions.
- [x] Commit: `calculator: async busy clipboard retry`

**Test checkpoint:** Build fresh binaries against the pinned SDK with `bosun run -- python3 ../SDK/tools/app_build.py . --no-test`, run `IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_window.Window.test_clipboard_isolated tests.test_window.Window.test_clipboard_frames tests.test_engine.Engine.test_standard -v` with mandatory non-skipped `OK`, run `python3 -m unittest tests.test_public -v` (all tests `OK`), and run `python3 scripts/todo-graph.py validate`.

> **Verified:** 2026-12-26 | §35 | d4c748f07616ccd3b623cf9ff46abf6721b30fa0
> **Review:** `docs/reviews/d01-t02-s35.json`

## 36. Scientific diagnostic error hints

> **Started:** 2026-12-26T20:04Z

**Corrected 2026-12-26:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T17:59:58Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s36-chain1.md`.

`design/SPEC.md` line 113 currently limits Scientific error copy to the five generic engine messages (`Cannot divide by zero`, `Result is undefined`, `Invalid input`, `Overflow`, `Unfinished expression`). Oliver Grant authorized the design direction on 26 December 2026 (request `1798278062216699-f9183d`, never attributed to Derick) to update `design/` first and pass the binding Claude Opus visual judge before building. That authorization settles the design direction (no new colour, no new row moving keys, secondary/critical existing styles, Light, Dark, and High Contrast); it is distinct from the specific contextual diagnostic copy introduced below in `design/SPEC.md`, which replaces the generic messages for missing operands, unknown functions, wrong argument counts, and invalid domains while retaining `Invalid input` / `calc_error_text(err)` fallback and updating the resolved proposal in `docs/design-proposals.md`.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages", "Numbers" and "Acceptance", `design/frames/scientific-light.png`, `design/frames/scientific-dark.png`, `design/frames/scientific-error-light.png`, `design/frames/scientific-error-dark.png`, `design/layout.json`, `docs/design-proposals.md`.
**Job:** tell the user what is wrong and how to fix it at the marked error position, beating Desmos Scientific Calculator by surfacing immediate, contextual, actionable guidance inline at the caret without opening another surface.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned Impossible SDK (`sdk.json` commit `261861fb13882b0a4b9ba8aa8cf6a9e5d928722f`); mixed DPI from 100 to 300 percent and monitor switches; live Windows text scaling through 225 percent; Light, Dark, and all four Windows High Contrast palettes; hostile, malformed, deeply nested, or Unicode typed, pasted, and persisted expressions up to `SCI_MAX_EXPRESSION` and `SCI_MAX_DEPTH`; pure-C zero-syscall zero-float engine portability; `CALC_MEMORY` allocation-failure rollback across evaluation, undo snapshot capture, undo, and redo; v1 binary `Store` forward/backward compatibility and safe recovery from damaged, interrupted, or non-reproducible error persistence; and partial redraw parity.

**Grounded design (2026-12-26, folding PreInvocation plan findings 1 to 15):**

- **Design surface (`design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-error-light.png`, `design/frames/scientific-error-dark.png`, `design/layout.json`, `docs/design-proposals.md`):** add the `Scientific error` reference state (`sin(30+)+2^3` displaying `"Enter a number after +"` with the error marker and caret right after `+`) to `design/SPEC.md` Acceptance table, `design/calculator.html`, `design/frames/scientific-error-{light,dark}.png`, and `design/layout.json`; update/remove the resolved `scientific-error-light.png` / `scientific-error-dark.png` proposal in `docs/design-proposals.md`; reuse existing `SystemFillColorCritical` (`c->ink` in High Contrast) with no new colour, no new row moving keys, and 18 DIP Semibold shrinking down to 11 DIP capped to `rr.h` with horizontal scroll and 2 px accent rail on overflow; run `python3 design/check_design.py`, `python3 scripts/design-lint.py`, and the binding Claude Opus visual judge at real size before building native code.
- **Contextual diagnostic copy (`design/SPEC.md` "Numbers" and "Pages"):** (1) `SCI_DIAG_MISSING_OPERAND`: `"Enter a number after <op>"` (ASCII `*`, `/`, `-` normalized to `×`, `÷`, `−`, plus `+`, `^`, `mod`, `√`, `,`), `"Enter a value inside ()"` for `()` or `(`, `"Enter a value for <fn>()"` for unfinished `sin(` or bare `sin`, or `"Enter a number here"` fallback; (2) `SCI_DIAG_UNKNOWN_FUNCTION`: `"Unknown function: <name>"` (clamped to 12 letters plus `…` when longer), or `"Unknown function"` fallback; (3) `SCI_DIAG_WRONG_ARGC`: `"<fn> expects 1 argument"` (1-arg functions) or `"root expects 2 arguments"` (2-arg `root`); (4) `SCI_DIAG_INVALID_DOMAIN`: `"sqrt requires value ≥ 0"`, `"ln requires value > 0"`, `"log requires value > 0"`, `"asin requires −1 to 1"`, `"acos requires −1 to 1"`, `"Factorial requires whole number ≥ 0"`, `"root degree cannot be 0"`, `"Even root requires value ≥ 0"`, `"Negative base needs integer power"`, or `"Invalid input"` fallback; (5) `SCI_DIAG_NONE` fallback: existing `calc_error_text(err)` (mapping `CALC_SYNTAX` to `"Invalid input"` in UI).
- **Engine (`engine/expr.h`, `engine/expr.c`, `engine/store.c`):** preserve existing signatures and semantics of `expr_eval`, `expr_eval_at`, `expr_validate`, `sci_diagnose_error`, `sci_equals`, and `calc_error_text` (`engine/big.c:6-18`); add NEW zero-allocation symbols `SciDiagKind` (`SCI_DIAG_NONE`, `SCI_DIAG_MISSING_OPERAND`, `SCI_DIAG_UNKNOWN_FUNCTION`, `SCI_DIAG_WRONG_ARGC`, `SCI_DIAG_INVALID_DOMAIN`), `SciDiagSub` (missing-operand contexts plus `SCI_DOM_SQRT`, `SCI_DOM_LN`, `SCI_DOM_LOG`, `SCI_DOM_ASIN`, `SCI_DOM_ACOS`, `SCI_DOM_FACT`, `SCI_DOM_ROOT_ZERO`, `SCI_DOM_ROOT_EVEN`, `SCI_DOM_POW_NEG`, `SCI_DOM_GENERIC`), `SciDiagDetail` (`SciDiagKind kind; SciDiagSub sub; uint8_t expected_argc; char subject[16]; size_t span_start, span_end, caret_pos; bool has_span;`), `Scientific.error_diag`, `sci_diag_format(const SciDiagDetail *diag, int fallback_error, char *out, size_t cap)`, `sci_clear_error(Scientific *s)`, `expr_eval_diag`, `expr_validate_diag`, `sci_paste_expression_diag` (wrapping `sci_paste_expression`), and `sci_diagnose_error_detail` (wrapping `sci_diagnose_error`).
- **Parser, precedence, and lifetime (`engine/expr.c`, `engine/store.c`):** (a) No surplus argument evaluation (finding 3): in `parse_word`, when a 1-arg function encounters `,` after arg 1 (`sin(1,2)`, `sin(1,1/0)`), do not parse or evaluate arg 2, record `SCI_DIAG_WRONG_ARGC` (`expected_argc = 1`, `subject = name`), and return `fail_at(P, CALC_SYNTAX, word_start)`; when `root` encounters a second `,` after arg 2 (`root(8,3,2)`, `root(8,3,1/0)`), do not parse or evaluate arg 3, record `SCI_DIAG_WRONG_ARGC` (`expected_argc = 2`, `subject = "root"`), and return `fail_at(P, CALC_SYNTAX, P->p)` preserving exact `CALC_SYNTAX` and byte offset at the second comma. (b) Auto-close and restart parity (finding 4): route both `sci_equals` and `sci_diagnose_error_detail` through one shared `sci_eval_with_diag` helper passing `orig_len = s->length` into `Parser` so synthesized `)` (`P->p >= orig_end`) is distinguished from explicit user `)` (`P->p < orig_end`); explicit `sin()` / `root()` yields `SCI_DIAG_WRONG_ARGC` (`CALC_SYNTAX`), unfinished `sin(` yields `SCI_DIAG_MISSING_OPERAND` (`"Enter a value for sin()"`, `CALC_SYNTAX`, `ep == 4`), unfinished `sin(30+` / `root(8,` yields `SCI_DIAG_MISSING_OPERAND` (`"Enter a number after +"` / `"Enter a number after ,"`, `CALC_UNFINISHED`, `ep == s->length`), and `()` / `(` yield `SCI_DIAG_MISSING_OPERAND` (`"Enter a value inside ()"`, `CALC_SYNTAX`, `ep == 1`), guaranteeing identical diagnostics before and after restart. (c) Separate offending span (finding 5): keep existing `error_pos` unchanged while populating UTF-8-aligned `diag.span_start`, `diag.span_end`, `diag.caret_pos`, `diag.has_span` (clamped to `orig_len`) on every `CALC_INVALID` domain failure (`sqrt`, `√`, `ln`, `log`, `asin`, `acos`, `root`, `^`, `!`), unknown function, wrong arity, and missing operand so nested functions (`sin(sqrt(-1))+2`), Unicode operators (`1+√(−4)×2`), and scrolled expressions mark and target the offending subexpression. (d) v1 Store compatibility (finding 7): `engine/store.c:216` calls `sci_diagnose_error_detail(s, &s->error_pos, &s->error_diag)`; v1 binary format and `s->display == calc_error_text(s->error)` (`"Syntax error"` for `CALC_SYNTAX`) stay byte-identical; if reconstruction returns `false` or hits OOM, zero `s->error_diag` safely so UI falls back without failing load. (e) Angle change and clear lifetime (finding 8): `sci_set_angle` calls `sci_clear_error(s)` when `s->angle != angle && !s->finished && s->error`; every edit, clear, reopen, recall, and success calls `sci_clear_error(s)`.
- **UI, clipboard, painting, capture (`src/standard.h`, `src/scientific.c`, `src/standard.c`, `src/clipboard.c`, `src/paint.c`, `src/capture.c`):** add `SciDiagDetail error_diag` to `SciUndo` (`src/standard.h:59-70`) and `char notice_buf[128]` to `Calculator` (`src/standard.h`); replace direct error-field clears in `src/scientific.c:770-772,857-859,1042-1044` with `sci_clear_error(&a->sci)`; in `src/standard.c:298-303` rollback angle-toggle failure via `scientific_restore_snapshot_direct(app, &snap)`; update `scientific_state_equal`, `scientific_capture_undo`, and `move_snapshot_to_sci` (`src/scientific.c:75,190-255`) for `error_diag`; update `scientific_present` (`src/scientific.c:563-573`) to format `a->shown` with `sci_diag_format` and `a->show_leading = true`; update `sci_error_layout_compute` (`src/scientific.c:914-985`) to highlight `[span_start, span_end)` when `has_span` (else single-glyph `error_pos`) and scroll it into view with 16 DIP margin; in `src/clipboard.c:518-527` call `sci_paste_expression_diag` and on refusal format into `a->notice_buf`, call `calculator_notify` (with `im_host_announce` matching `§35`), and leave `a->sci`, `a->shown`, and `a->sci_undo` untouched (distinct from `D01 T02 §41` transport/OS clipboard errors); in `src/paint.c` add `scientific_paint_error_hint` called from `control()` for `RESULT` when `sci_err`, starting at `min(scale_text(18 DIP, text_scale), box_h_dip * 5 / 6)`, binary-searching whole DIP down to `11` DIP checking both `layout.width <= space * IM_ONE` and `layout.height <= box.h * IM_ONE`, and scrolling horizontally with the 2 px accent rail (`a->overflow`, `a->show_leading = true`) when still wider than `space` at 11 DIP with non-overlapping separation from `sci_expr_rect` and stationary keypad rows; update `src/capture.c:339-344` `scientific_error_example` to assert `!a->sci.finished && a->sci.error == CALC_SYNTAX && a->sci.has_error_pos && a->sci.error_diag.kind == SCI_DIAG_MISSING_OPERAND && txt_eq(a->shown, "Enter a number after +") && a->sci.error_pos == 7 && a->sci.caret == 7`; UIA screen-reader delivery and withdrawal cross-referenced to `D01 T02 §23` (`-> XREF: D01 T02 §23`).

**Note (2026-12-26, folding replan review findings 1 to 10):** `design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-error-{light,dark}.png`, `design/layout.json`, `docs/design-proposals.md`, `engine/expr.c`, `engine/store.c`, `src/clipboard.c`, `src/paint.c`, `src/scientific.c`, and `src/capture.c` already carry the `§36` base implementation (commit `11e92e4`); the follow-up commit folds caret-equals-target, oversized-span caret-priority scrolling, fractional root degree (`SCI_DOM_GENERIC`), persisted-error-code match on restart reconstruction, deterministic OOM rollback sweeps, generic paste refusal routing through `sci_diag_format`, live DPI/text_scale/diagnostic redraw parity, overflowing hint keyboard/pointer/touch scrolling with rail and pixel proofs, and Desmos-style inline nested-error recovery tests.

**Build order:**

1. Update `design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-error-{light,dark}.png`, `design/layout.json`, and `docs/design-proposals.md` with the exact contextual diagnostic copy and `Scientific error` reference state (`sin(30+)+2^3`). Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, and the binding Claude Opus visual judge pass at real size.
2. Implement NEW zero-allocation `SciDiagKind`, `SciDiagSub`, `SciDiagDetail`, `sci_diag_format`, `sci_clear_error`, `expr_eval_diag`, `expr_validate_diag`, `sci_paste_expression_diag`, `sci_diagnose_error_detail`, and shared `sci_eval_with_diag` in `engine/expr.h`, `engine/expr.c`, and `engine/store.c` without changing existing public signatures, `error_pos`, `calc_error_text`, or v1 Store serialization. Done when: `engine-tests` and `store-tests` verify all four categories, exact contextual wording, non-evaluating surplus arg counting, auto-close restart parity, offending spans for domain errors, angle-change invalidation, OOM rollback, and v1 Store round-trip/recovery.
3. Wire `src/standard.h`, `src/scientific.c`, `src/standard.c`, `src/clipboard.c`, `src/paint.c`, and `src/capture.c` for diagnostic display, offending-span highlighting, paste refusal notices, undo/redo/angle lifetime, `scientific_paint_error_hint` scaling/scroll, and exact `Scientific error` capture assertions. Done when: fresh build passes `test_engine`, `test_store`, `test_standard`, `test_redraw`, `test_surface`, `check_native.py "Scientific" "Scientific preview" "Scientific error" --below-title`, independent 4-palette HC x DPI x live text-scale tests through 225%, and the binding Claude Opus native visual judge.

- [x] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-error-{light,dark}.png`, `design/layout.json`, and `docs/design-proposals.md` with the exact contextual diagnostic copy for missing operands, unknown functions, wrong argument counts, and invalid domains (retaining `Invalid input` / `calc_error_text(err)` fallback) and the `Scientific error` reference state (`sin(30+)+2^3` showing `"Enter a number after +"`), distinguishing Oliver Grant's design direction (`1798278062216699-f9183d`) from the specific copy. Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, and the binding Claude Opus visual judge return clean results on `scientific-error-{light,dark}.png` at real size and the resolved proposal line in `docs/design-proposals.md` is removed. Cheaper substitute: keeping generic category labels (`Missing operand`), adding new colour/rows, or changing `src/scientific.c` before updating `design/`. Source: `docs/reviews/01-calculator/D01-T02-s16.md` gap 7.
- [x] Add NEW zero-allocation typed diagnostics (`SciDiagKind`, `SciDiagSub`, `SciDiagDetail`, `Scientific.error_diag`, `sci_diag_format`, `sci_clear_error`, `expr_eval_diag`, `expr_validate_diag`, `sci_paste_expression_diag`, `sci_diagnose_error_detail`, shared `sci_eval_with_diag`) in `engine/expr.h`, `engine/expr.c`, and `engine/store.c` with non-evaluating surplus argument counting (`root(8,3,2)`, `root(8,3,1/0)`, `sin(1,2)`, `sin(1,1/0)`), auto-close vs explicit-`)` precedence, separate UTF-8 offending spans for domain errors (`sqrt`, `√`, `ln`, `log`, `asin`, `acos`, `root`, `^`, `!`), `sci_set_angle` invalidation, and unchanged v1 Store wire format and `s->display`. Done when: `tests.test_engine.Engine.test_engine` and `tests.test_engine.Engine.test_store` pass with zero skips covering all categories, exact copy, restart parity, v1 fixture decoding, failed-reconstruction fallback, `CALC_MEMORY` rollback, and `calc_live_bytes() == 0`. Cheaper substitute: parsing English strings in `src/scientific.c`, evaluating surplus args, or breaking v1 `s->display == calc_error_text(s->error)`.
- [x] Wire `src/standard.h`, `src/scientific.c`, `src/standard.c`, `src/clipboard.c`, `src/paint.c`, and `src/capture.c` for `sci_diag_format` display, offending-span highlight and 16 DIP scroll margin, `SciUndo.error_diag` equality/rollback (`scientific_state_equal`, `tests/engine_tests.c:4685-4686`, `tests/standard_tests.c:6661,6773,7121,9224,9237`), `sci_clear_error` across keyboard/pointer/angle/edit routes, atomic angle-toggle rollback, paste refusal notices via `a->notice_buf` leaving expression and undo history intact, `scientific_paint_error_hint` (18 DIP down to 11 DIP checking width and height, horizontal scroll + 2 px accent rail on overflow, stationary keys), exact `scientific_error_example` assertions, and `D01 T02 §23` UIA cross-reference. Done when: `tests.test_engine.Engine.test_standard`, `tests.test_engine.Engine.test_redraw`, `tests.test_surface`, `tools/check_native.py "Scientific" "Scientific preview" "Scientific error" --below-title`, and independent 4-palette HC x 100-300% DPI x live `text_scale` through 225% checks exit 0 with zero skips and the Claude Opus native visual judge returns `DESIGN: clean`. Cheaper substitute: fixed unmeasured font size, checking width only, leaving `src/capture.c` accepting any error, or skipping `test_store`/`test_redraw`/paste refusal/HC checks.
- [x] Commit: `calculator: scientific diagnostic hints`

**Test checkpoint:** `bosun run -- python3 ../SDK/tools/app_build.py . --no-test && IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_engine tests.test_engine.Engine.test_store tests.test_engine.Engine.test_standard tests.test_engine.Engine.test_redraw tests.test_surface -v && python3 design/check_design.py && python3 scripts/design-lint.py && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 tools/check_native.py "Scientific" "Scientific preview" "Scientific error" --below-title && python3 scripts/todo-graph.py validate` exits 0 with zero skipped tests (`OK`, never `skipped=`).

> **Verified:** 2026-12-26 | §36 | 0c48353d3916a4b8bde1b3b3c18cd7e6fb88063b
> **Review:** `docs/reviews/d01-t02-s36.json`

## 37. Programmer carry indicator

> **Started:** 2026-12-26T22:03Z

**Corrected 2026-12-27:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-26T21:58Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s37-chain1.md`.

`design/frames/programmer-light.png` and `design/frames/programmer-bits-light.png` show no carry-flag indicator in the Programmer strip. Showing the current `prog.carry` bit cleanly for `RCL`/`RCR` inspection adds visible chrome beyond the approved design; Oliver Grant authorized the design direction on 26 December 2026 (request `1798278062216699-f9183d`, never attributed to Derick) to update `design/` first and pass the binding Claude Opus visual judge before building.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/programmer-light.png`, `design/frames/programmer-dark.png`, `design/frames/programmer-bits-light.png`, `design/frames/programmer-bits-dark.png`, `design/frames/programmer-carry-light.png`, `design/frames/programmer-carry-dark.png`, `design/layout.json`, `docs/design-proposals.md`.
**Job:** let the user inspect the carry flag before and after `RCL` and `RCR`.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned Impossible SDK (`sdk.json` commit `261861fb13882b0a4b9ba8aa8cf6a9e5d928722f`); mixed DPI from 100 to 300 percent and monitor switches; live Windows text scaling through 225 percent and narrow-width strip reflow with shared non-overlapping geometry across painting, hit testing, focus, and window sizing; Light, Dark, and all four Windows High Contrast palettes with guaranteed foreground/background contrast (`IM_SLOT_COLOR_WINDOW_TEXT` on `IM_SLOT_COLOR_WINDOW`) and explicit text and weight cues (never colour alone); carry-state integrity across all mutating and preserving transitions (`ADD`, `SUBTRACT`, `SHL`, `SHR`, `ASR`, `ROL`, `ROR`, `RCL`, `RCR`, chained operators, repeated equals, zero-count operations, `CLEAR`, ordinary `CE` vs error-clearing `CE`, history recall, memory recall/paste, error/div-by-zero, base/word-size/signedness switches, bit toggles, word-narrow undo via `Ctrl+Z`, and `CALC_MEMORY` rollback); v1 binary `Store` read-back of `prog.carry` and displayed flag (assigning interrupted writes, sharing violations, full disks, and damaged-storage recovery to `D01 T02 §22`); screen-reader read-only status contract without extra Tab stops or duplicate announcements (assigning SDK UIA bridge and Windows client assertions to `D01 T02 §23`); partial redraw parity (`test_redraw`); and interactive `design/calculator.html` carry parity including `Asr`, `RCL`, and `RCR`.

**Grounded design (2026-12-26, folding plan review chain 1 findings 1 to 9):**

- **Design surface and approval gate (Findings 5, 6, 8, 9):** place a quiet read-only status label `Carry 0` / `Carry 1` inside the existing 32 DIP Programmer strip (`.prow`, no new row and no moved keys at 100% scale), immediately left of `Signed` / `Unsigned` (`2 px` flex gap, `8 px` horizontal padding, `13 px` Selenium UI with tabular digits `tnum`), reserving `max(width("Carry 0", 400), width("Carry 1", 600))` so Regular (`400`) and Semibold (`600`) transitions never shift neighbouring rectangles in Keypad or Bits views, including while a rotation is pending. When `carry == 0`: Regular (`400`), `TextFillColorSecondary` (`var(--t2)` / `c->dim`; `IM_SLOT_COLOR_WINDOW_TEXT` in High Contrast). When `carry == 1`: Semibold (`600`), `cyan` (`var(--cyan)` / `c->accent`; `IM_SLOT_COLOR_WINDOW_TEXT` in High Contrast, never `IM_SLOT_COLOR_HIGHLIGHT` as text foreground on window background), combining digit, weight, and theme-appropriate ink cues (never colour alone). Add `Programmer carry` reference state (`FF + 1 =` in HEX, BYTE, unsigned -> result `0`, `Carry 1`) to `design/SPEC.md` Acceptance table, `design/calculator.html`, `design/frames/programmer-carry-{light,dark}.png`, and `design/layout.json`, alongside updated `Programmer` and `Programmer bits` (`Carry 0`). In `design/calculator.html`, track `S.p.carry`, `S.p.lastOp`, and `S.p.lastB`; add right-click/`Shift+F10` context menus on `»` (`Asr`), `ROL` (`RCL`), and `ROR` (`RCR`); implement exact BigInt carry semantics across `+`, `−`, `«`, `»`, `Asr`, `ROL`, `ROR`, `RCL`, `RCR`, repeated `=`, ordinary `CE` (preserves carry) vs error recovery (clears carry), `C`, and mode reset; expose `role="status"` on the read-only Carry element. Reconcile approval wording with Oliver Grant's design direction (`1798278062216699-f9183d`, never attributed to Derick), and pass `python3 design/check_design.py`, `python3 scripts/design-lint.py`, interactive `tests/test_check_design.py` carry tests (independent of seeded states), and the binding Claude Opus design visual judge at real size on `programmer-{light,dark}.png`, `programmer-bits-{light,dark}.png`, and `programmer-carry-{light,dark}.png` before native implementation.
- **Native rendering, shared strip geometry, persistence, UIA, and capture (Findings 1, 2, 3, 4, 5, 7, 9):** paint the read-only `Carry 0` / `Carry 1` indicator in `paint_strip` (`src/programmer.c`) using `a->prog.carry` (`c->dim` Regular 400 when false, `c->accent` Semibold 600 when true; `c->ink` / `IM_SLOT_COLOR_WINDOW_TEXT` for both in High Contrast; tabular `tnum` feature; `RowItem` recorded with `control = NO_CONTROL` and name `"Carry 0"` / `"Carry 1"` so keyboard focus traversal `PROG_VIEW_KEYS`..`PROG_WORD_SIZE` adds zero extra Tab stops). Introduce shared `prog_strip_layout` geometry used identically by painting, hit testing, focus, and window sizing (`prog_layout_metrics` / `programmer_extra_height_for_scale` / `src/window.c`): strip buttons occupy ONLY `[y, y + btn_h]` (never any carry sub-row); cache `strip_carry_w = max(measure("Carry 0", 400), measure("Carry 1", 600))` in `ProgUi` (`ensure_strip_widths`); wrap `Carry 0` / `Carry 1` onto a dedicated right-aligned sub-row `[y + btn_h + 2, y + btn_h + 2 + carry_h]` whenever measured inline widths collide with `Bits` (`inline_left < bits_right + 4 DIP`, including below 150% text scale when measured widths require it!), and verify clicking the Carry area returns `NO_CONTROL` and changes nothing. Keep `engine/prog.c` and `engine/store.c` exact carry semantics intact. Add `programmer-carry` capture fixture in `src/capture.c` (`FF + 1 =` in HEX, BYTE, unsigned -> asserts `a->prog.value == 0 && a->prog.carry && a->prog.bits == 8 && !a->prog.is_signed`). Verify rendered `Carry` label before and after both `RCL` and `RCR` via actual context-menu commands with independent expected values and carry (including chained operators, repeated `=`, and zero-count shifts/rotates), after Store read-back, after word-narrow `Ctrl+Z` undo, across `CALC_MEMORY` allocation failures (no speculative flag visible, clean retry), across ordinary `CE` vs error-clearing `CE`, across all 4 HC palettes x 100-300% DPI x 100-225% `text_scale`, across partial vs full redraw (`test_redraw`), and asserting unchanged neighbouring strip rectangles across `Carry 0` <-> `Carry 1` transitions in Keypad and Bits views. Interrupted writes, sharing violations, full disks, and damaged-storage recovery are owned by `D01 T02 §22` (`-> XREF: D01 T02 §22`); SDK UIA bridge and Windows screen-reader client assertions (discoverable read-only status, initial value, change notifications, zero extra Tab stops, no duplicate result announcements) are owned by `D01 T02 §23` (`-> XREF: D01 T02 §23`).

**Build order:**

1. Update `design/SPEC.md`, `design/calculator.html`, `design/frames/programmer-{light,dark}.png`, `design/frames/programmer-bits-{light,dark}.png`, `design/frames/programmer-carry-{light,dark}.png`, and `design/layout.json` with the `Carry 0` / `Carry 1` strip indicator (reserved max width, `role="status"`, High Contrast `WINDOW_TEXT`), interactive `Asr`/`RCL`/`RCR` menus and carry semantics, and `Programmer carry` reference state. Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, interactive `tests/test_check_design.py` carry tests, and the binding Claude Opus design visual judge return clean results on Light/Dark frames at real size.
2. Implement `prog_strip_layout` shared geometry, `ProgUi` max-width caching, `paint_strip` read-only `Carry 0` / `Carry 1` indicator (`c->ink` in High Contrast, `control = NO_CONTROL`), `programmer-carry` in `src/capture.c`, and full runtime/redraw/persistence/undo/OOM/HC/DPI/text_scale regression tests. Done when: fresh build passes all 8 suites, `check_native.py "Programmer" "Programmer bits" "Programmer carry" --below-title`, and the binding Claude Opus native visual judge.

- [x] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/programmer-{light,dark}.png`, `design/frames/programmer-bits-{light,dark}.png`, `design/frames/programmer-carry-{light,dark}.png`, and `design/layout.json` with the quiet read-only `Carry 0` / `Carry 1` strip indicator (reconciled with Oliver Grant's design direction `1798278062216699-f9183d`, never attributed to Derick; reserved max width across Regular 400 and Semibold 600; `role="status"`; High Contrast `IM_SLOT_COLOR_WINDOW_TEXT` foreground), `Programmer carry` reference state (`FF + 1 =` in HEX, BYTE, unsigned -> `0`, `Carry 1`), and interactive `S.p.carry` tracking including `Asr`, `RCL`, and `RCR` context menus, repeated equals, ordinary `CE` preservation, and error clearing. Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, `python3 -m unittest tests.test_check_design -v` (exercising interactive `RCL`/`RCR`/`Asr` independently of seeded states), and the binding Claude Opus design visual judge return clean results on `programmer-{light,dark}.png`, `programmer-bits-{light,dark}.png`, and `programmer-carry-{light,dark}.png` at real size. Cheaper substitute: adding unapproved chrome to `src/programmer.c`, skipping Bits or `calculator.html` updates, or omitting `RCL`/`RCR`/`Asr` from the working design. Source: `docs/reviews/01-calculator/D01-T02-s17-chain1.md` finding 16.
- [x] Render the read-only `Carry 0` / `Carry 1` indicator in `src/programmer.c` using shared `prog_strip_layout` geometry (strip buttons capped at `[y, y + btn_h]`, `ensure_strip_widths` caching max Regular/Semibold label width, dedicated non-interactive sub-row whenever measured widths collide including below 150% `text_scale`, `c->ink` / `IM_SLOT_COLOR_WINDOW_TEXT` for both states in High Contrast, `control = NO_CONTROL`, zero extra Tab stops), add `programmer-carry` in `src/capture.c`, and cross-reference `D01 T02 §22` (damaged/interrupted/full-disk storage recovery) and `D01 T02 §23` (UIA bridge and Windows client assertions). Done when: `tests.test_engine.Engine.test_engine`, `tests.test_engine.Engine.test_store`, `tests.test_engine.Engine.test_standard`, `tests.test_engine.Engine.test_redraw`, `tests.test_surface`, `tests.test_check_design`, `tests.test_check_native`, `tests.test_public`, and `tools/check_native.py "Programmer" "Programmer bits" "Programmer carry" --below-title` exit 0 with zero skips verifying rendered `Carry` before and after menu-driven `RCL`/`RCR`, `ADD`, `SUBTRACT`, shifts, rotates, chained ops, repeated `=`, zero-count ops, `CLEAR`, ordinary `CE` vs error `CE`, history/memory recall, base/word-size/signedness switches, bit toggles, word-narrow `Ctrl+Z` undo, `CALC_MEMORY` rollback with no speculative flag visible, v1 Store read-back, clicking Carry returns `NO_CONTROL` and changes nothing, unchanged neighbouring rectangles across `Carry 0`/`Carry 1` in Keypad and Bits views, 4 HC palettes x 100-300% DPI x 100-225% `text_scale`, partial vs full redraw parity, and the Claude Opus native visual judge returns `DESIGN: clean`. Cheaper substitute: hard-coding `0`, colour-only cue, `IM_SLOT_COLOR_HIGHLIGHT` text foreground in High Contrast, overlapping sub-row hit targets, or proving addition only without `RCL`/`RCR`.
- [x] Commit: `calculator: programmer carry indicator`

**Test checkpoint:** `bosun run -- python3 ../SDK/tools/app_build.py . --no-test && IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -m unittest tests.test_engine.Engine.test_engine tests.test_engine.Engine.test_store tests.test_engine.Engine.test_standard tests.test_engine.Engine.test_redraw tests.test_surface tests.test_check_design tests.test_check_native tests.test_public -v && python3 design/check_design.py && python3 scripts/design-lint.py && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 tools/check_native.py "Programmer" "Programmer bits" "Programmer carry" --below-title && python3 scripts/todo-graph.py validate` exits 0 with zero skipped tests (`OK`, never `skipped=`).

> **Verified:** 2026-12-27 | §37 | 3d20eec210f15e3d4fa25442343778213fcac5ba
> **Review:** `docs/reviews/d01-t02-s37.json`

## 38. Programmer persistent shift mode

> **Started:** 2026-12-27T02:02Z

**Corrected 2026-12-27:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-27T01:55Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s38-chain1.md`.

**Corrected 2026-12-27 (folding chain-2 plan review cc65fab findings 1 to 7):** (1) Atomic 1-bit rotate (`run_prog_rotate_carry_one`) runs on a stack copy `Prog staged = a->prog;` (`prog_key(&staged, rot_key)` evaluates any pending binary op via `key_operator` with zero history allocation and stops immediately on `CALC_DIV_ZERO` without injecting `1`, then `prog_key(&staged, PROG_KEY_1)` and `prog_key(&staged, PROG_KEY_EQUALS)` perform the single history allocation); on `CALC_MEMORY`, `staged` is discarded so all 1,000 history entries, order, `history.gen`, `list_gen`, `a->prog`, `carry`, `pending`, `expr`, and `undo` survive intact, tested by injecting allocation failure at each allocation with a full 1,000-entry history. (2) Selecting any radio item in `PROG_MENU_SHIFT_RIGHT`, `PROG_MENU_ROL`, or `PROG_MENU_ROR` BOTH sets the persistent preference (`shift_arithmetic` / `rotate_carry`) AND immediately executes `run_prog_key(w, chosen_key)` identically across idle, `after_op` pending replacement, pending binary op with entered operand (evaluating it first and preserving the new preference even on `CALC_DIV_ZERO`), and reselecting an already-checked item (reconciling `tests/standard_tests.c:11401-11404,11506-11511` and HTML); non-mutating preference toggling is exclusively via `F3`/`F4`. (3) Unified error-state policy: while `a->prog.error != 0`, radio menu items stay disabled (showing preserved `.checked` state), and `F3`, `F4`, `Ctrl+Shift+L`, and `Ctrl+Shift+R` are refused with zero preference or error mutation identically in native and HTML; after clearing the error (`C`, `CE`, Backspace, digit), preserved preferences remain active. (4) Real Windows symlink and junction redirection tests for load, save, and quarantine are assigned to `D01 T02 §22` (`-> XREF: D01 T02 §22`). (5) Add `programmer-rol-menu` and `programmer-ror-menu` captures to `src/capture.c` alongside `programmer-shift-menu`; have Claude Opus native visual judge inspect all four (`programmer-shift`, `programmer-shift-menu`, `programmer-rol-menu`, `programmer-ror-menu` in Light and Dark), and test all three menus at minimum width (`400 DIP`) and max `text_scale` (`225%`) + DPI `100` to `300` for non-clipping labels/hints, checked states, separator placement, and >= 32 DIP targets. (6) Require a live native round-trip starting from actual menu and keyboard interactions through `programmer_to_store` -> `store_file_save` -> `store_file_load` -> `programmer_from_store` into a fresh `Calculator` asserting effective operations, key labels, `RowItem.name`, and radio `.checked` states across all 4 combinations and reset to `(false, false)`. (7) Show `F3`/`F4` toggle shortcuts in the existing radio menu hints (`"LSR · F3"`, `"ASR · F3"`, `"ROL · F4"`, `"RCL · F4"`, `"ROR · F4"`, `"RCR · F4"`) alongside `"Ctrl+Shift+L"` / `"Ctrl+Shift+R"` on the 1-bit rotate commands in both native and `design/calculator.html`. **Corrected 2026-12-27 (SDK pin):** `sdk.json` moved from `261861fb13882b0a4b9ba8aa8cf6a9e5d928722f` to `cb57503a1a53c815fe0ec3316514547330b5e444` in `818c814` for `wrap_labels` (Round 1 Finding 9, approved in SDK Round 14 at `637f9ad4f`, SDK CI run `52077042357`, full zero-skip 50-test checkpoint `task-7012`) while keeping the plan-reviewed Threat model line immutable per `scripts/review-dispatch.py:3017-3041`.

`src/programmer.c` currently opens the shift/rotate context menu on every arithmetic shift (`Asr`) or through-carry rotation (`RCL`, `RCR`). Oliver Grant authorized the design direction on 26 December 2026 (request `1798278062216699-f9183d`, never attributed to Derick) to update `design/` first and pass the binding Claude Opus visual judge at real size before building. This section also incorporates `D01 T02 §37` Gap 3: an atomic single-bit rotate-through-carry keyboard chord while preserving variable-count shift and rotate commands.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/programmer-light.png`, `design/frames/programmer-dark.png`, `design/frames/programmer-bits-light.png`, `design/frames/programmer-bits-dark.png`, `design/frames/programmer-shift-light.png`, `design/frames/programmer-shift-dark.png`, `design/layout.json`, `docs/design-proposals.md`.
**Job:** let the user run repeated arithmetic shifts or through-carry rotations with one activation after selecting a shift or rotate mode, and perform single-bit rotate-through-carry without reopening a menu.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned Impossible SDK (`sdk.json` commit `261861fb13882b0a4b9ba8aa8cf6a9e5d928722f`); mixed DPI from 100 to 300 percent, live Windows text scaling through 225 percent, and Light, Dark, and all four Windows High Contrast palettes where active shift and rotate modes are communicated by key-label text (`»` vs `ASR`, `ROL`/`ROR` vs `RCL`/`RCR`) and radio menu checkmarks (never colour alone); mode integrity across pointer clicks, pen barrel, 450 ms touch long-press and cancellation, `Shift+F10`/Menu, `Escape` focus restore, keyboard activation (`>`, `L`, `R`, `F3`, `F4`, `Ctrl+Shift+L`, `Ctrl+Shift+R`), Bits-view `F3`/`F4` refusal, pending-op non-misrepresentation, error states, `C`/`CE`/base/word-size/signedness/Bits/history-recall/`Ctrl+Z` narrowing undo, and atomic `Ctrl+Shift+L`/`Ctrl+Shift+R` transaction and `CALC_MEMORY` rollback; untrusted, malformed, and truncated v1 Store bytes (`EXT_PROG_SHIFT` validation, duplicate/reserved tags, and `STORE_EXTENSIONS` overflow), plus `store_file` persistence failures (interrupted writes, full disks, sharing violations, concurrent writers, failed-save recovery preserving the last valid state, symlinks/junctions, and damaged-file quarantine, with full application close/reopen startup wiring bound to `D01 T02 §22`); screen-reader UIA assertions bound to `D01 T02 §23`; partial vs full redraw parity (`test_redraw`); key-guide hash parity (`tests.test_public`); and interactive `design/calculator.html` parity.

**Grounded design (2026-12-27, folding plan review chain 1 findings 1 to 11):**

- **Design surface, separate alternative frames, and HP-16C menu ergonomics (Findings 6, 8, 11):** keep default frames (`Programmer`, `Programmer bits`, `Programmer carry`) unchanged (`»`, `ROL`, `ROR`), and add a separate alternative state `Programmer shift` (`80 Asr 1 =`, `RCL 1 =`, `Asr` pending in HEX, BYTE, Unsigned -> `80`, `Carry 1`, keys labeled `ASR` with pending cyan ring, `RCL`, and `RCR`) in `design/SPEC.md`, `design/calculator.html`, `design/frames/programmer-shift-{light,dark}.png`, `design/layout.json`, and `src/capture.c` (`state_name` checked before `programmer-carry`, plus `programmer-rol-menu` and `programmer-ror-menu` captures alongside `programmer-shift-menu`). Switch all three shift/rotate context menus (`PROG_MENU_SHIFT_RIGHT`, `PROG_MENU_ROL`, `PROG_MENU_ROR` and HTML `pm`) to radio items with checked active mode and aligned WinUI labels plus shortcut hints (`Logical shift right` / `LSR · F3`, `Arithmetic shift right` / `ASR · F3`, `Rotate left` / `ROL · F4`, `Rotate left through carry` / `RCL · F4`, `Rotate right` / `ROR · F4`, `Rotate right through carry` / `RCR · F4`), resolving the `IM_MENU_COMMAND` 33 px vs 32 px pitch discrepancy in `docs/design-proposals.md`. To match HP-16C single-bit rotate ergonomics for pointer/touch users (Finding 11), append `IM_MENU_SEPARATOR` + `IM_MENU_COMMAND` `"Rotate left 1 bit through carry"` (`Ctrl+Shift+L`) to `PROG_MENU_ROL` and `"Rotate right 1 bit through carry"` (`Ctrl+Shift+R`) to `PROG_MENU_ROR` (and matching `'-'` + command items in `design/calculator.html`), giving pointer/touch users 2-action single-bit rotate-through-carry with shortcut discovery while preserving variable-count commands and active `rotate_carry` mode; keep the corner menu-cue proposal in `docs/design-proposals.md:31`. In `design/calculator.html`, wire interactive `S.p.shiftArith`, `S.p.rotateCarry`, `F3`/`F4` (refused in Bits view with quiet notice `"Switch to Keypad to change shift mode"` and refused in error state), `>`/`L`/`R`, and `Ctrl+Shift+L`/`Ctrl+Shift+R`. Pass `design/check_design.py`, `scripts/design-lint.py`, interactive `tests/test_check_design.py` tests (including negative mutations on `programmer-shift`), and binding Claude Opus visual judge on `programmer-shift-{light,dark}.png` at real size before native build.
- **Pending-op, Bits-view, and `Ctrl+Shift+L`/`Ctrl+Shift+R` transaction contracts (Findings 1, 2, 8):** `F3` and `F4` affect subsequent activations ONLY and never mutate `a->prog.pending`, `acc`, `after_op`, `last_op`, `last_operand`, or `expr`; update `prog_key_is_pending(const Calculator *a, const Prog *p, ProgKey k)` (and HTML `.pend`) so the pending cyan ring lights key 9/30/31 ONLY when `p->pending` matches the key's current displayed operation (clicking the relabeled key while `after_op` is true replaces `p->pending` and lights the ring). In Bits view, refuse `F3` and `F4` without changing modes, retain focus on the active bit, display and announce `"Switch to Keypad to change shift mode"` via `calculator_notify` on the existing secondary expression row (clearing on next key or timeout), preserve active modes across Bits-view switches, and keep `>`/`L`/`R` following the active mode. For `Ctrl+Shift+L` and `Ctrl+Shift+R` (and matching menu 1-bit commands): in error state (`a->prog.error != 0`) refuse with zero state change; if `pending != PROG_OP_NONE && !after_op` (e.g. `8 ÷ 0` or `10 + 2`), snapshot `Prog` and `ProgUi` expression fields, evaluate the pending expression first via `run_prog_key(w, PROG_KEY_EQUALS)`, and STOP on the first failure (`a->prog.error != 0` or `a->notice != NULL`) without injecting synthetic digit `1` (rolling back on `CALC_MEMORY`); if `pending != PROG_OP_NONE && after_op` replace the pending op and rotate `acc` by 1, else rotate `value` by 1; snapshot `Prog` and `ProgUi` expression fields before `RCL`/`RCR` + `1` + `=` and roll back atomically on `CALC_MEMORY` with notice, preserving `shift_arithmetic`, `rotate_carry`, and `undo`, and verifying value, carry, expression, history, `last_op`/`last_operand`, and undo after both success and refusal.
- **Store persistence, `store_file` integration, and `§22` deferral (Findings 3, 4):** add `bool prog_shift_arith, prog_rotate_carry` (default `false` in `store_new()`) to `Store` (`engine/store.h`); encode via append-only v1 extension `EXT_PROG_SHIFT = 0x50534831u` (`"PSH1"`, 1-byte bitmask `bit 0 = prog_shift_arith, bit 1 = prog_rotate_carry`), emitted only when non-zero so default v1 wire bytes stay identical; validate on decode (`length == 1`, `byte <= 3`, no duplicate tag, rejected in opaque `s->extensions`, enforced against `STORE_EXTENSIONS` -> `STORE_LIMIT`); absent `EXT_PROG_SHIFT` defaults both to `false`. Prove BOTH `store_encode`/`store_decode` AND real `store_file_save`/`store_file_load` integration across all 4 combinations plus reverting `(true,true) -> (false,false)` and corrupt/truncated `EXT_PROG_SHIFT` quarantine (`FILE_RECOVERED`). Explicitly defer full application window close/reopen startup wiring and interrupted-write/full-disk/sharing-violation/concurrent-writer recovery tests to `D01 T02 §22` (`-> XREF: D01 T02 §22`).
- **Native wiring, existing helpers, carry tests, input/a11y/scale proofs, and key guide (Findings 5, 7, 9, 10):** add `bool shift_arithmetic, rotate_carry` to `ProgUi` (`src/standard.h`), zeroed on `programmer_init`, synced in `programmer_to_store`/`programmer_from_store`, and tracked in `Look`/`look()`/`ask()` in `src/standard.c` (plus `a->revision++` on change) for full/partial redraw parity. Add `prog_effective_key` and `prog_key_label`, and extend the EXISTING `prog_key_name` (`src/programmer.c:86-94`, Finding 10) to accept `const Calculator *a`, updating all callers including `paint_keypad` recorded and painted labels (key 9 `»`/`ASR`, key 30 `ROL`/`RCL`, key 31 `ROR`/`RCR`, dynamic `RowItem.name` `"Shift right"`/`"Arithmetic shift right"`, `"ROL"`/`"RCL"`, `"ROR"`/`"RCR"`). Preserve both mode preferences across `C`, `CE`, errors, base/word-size/signedness/Bits switches, history recall, and `Ctrl+Z` narrowing undo. Update existing carry tests in `tests/standard_tests.c:11426-11465` (Finding 5) to prove `C` preserves `rotate_carry = true` (key 30 runs `RCL` -> `00`, Carry 1) before explicitly restoring circular mode (`ROL`) for ordinary rotation assertions. Prove event-driven input/accessibility/scale behavior (Finding 9): mouse right-click, pen barrel (`IM_PEN_FLAG_BARREL`), 450 ms touch long-press and move/up cancellation (no execution), `Shift+F10`/Menu, keyboard Arrow+Enter, `Escape` focus restore, error-disabled items, checked/unchecked radio items across ALL THREE menus, dynamic `RowItem.name`, live DPI (`100`<->`300`) and `text_scale` (`100`<->`225`) transitions while a menu is open, and 4 HC palettes x DPI `{100,150,200,300}` x `text_scale` `{100,150,200,225}`; bind Windows UIA client checks to `D01 T02 §23` (`-> XREF: D01 T02 §23`). Update `docs/guide/keys.md` and `tests/test_public.py` `READ`/`TAKES` hashes; verify `docs/screenshots/` stays fresh (`program_pages.py check .`); enforce zero-skip testing and verify negative mutations fail when mode dispatch, `EXT_PROG_SHIFT` persistence, or checked-state/label rendering is removed (Finding 7).

**Build order:**

1. Update `design/SPEC.md`, `design/calculator.html`, `design/frames/programmer-shift-{light,dark}.png`, `design/layout.json`, and `docs/design-proposals.md` with persistent `shift_arithmetic`/`rotate_carry` modes, radio context menus with 1-bit rotate-through-carry command items, Bits-view `F3`/`F4` refusal, `Programmer shift` reference state, and interactive `F3`/`F4`/`>`/`L`/`R`/`Ctrl+Shift+L`/`Ctrl+Shift+R` parity. Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, `tests.test_check_design` (interactive, radio, Bits refusal, 1-bit rotate, pending-ring non-misrepresentation, and negative mutations on `programmer-shift`), and the binding Claude Opus design visual judge return clean results at real size with zero skips.
2. Add `prog_shift_arith`/`prog_rotate_carry` and append-only `EXT_PROG_SHIFT` (`0x50534831u`) persistence to `engine/store.h` and `engine/store.c` with strict decode validation, default-byte preservation, and `store_file` integration tests. Done when: `tests.test_engine.Engine.test_store` and `store_file` tests in `tests.test_engine.Engine.test_standard` verify all 4 combinations, reverting `(true,true) -> (false,false)`, default wire compatibility, absent-tag v1 decode, truncated/corrupt `EXT_PROG_SHIFT` quarantine (`FILE_RECOVERED`), malformed/duplicate/out-of-range/reserved/budget refusal, and `calc_live_bytes() == 0`.
3. Wire `ProgUi` persistent modes, `prog_effective_key`/`prog_key_label`/extended `prog_key_name`, `IM_MENU_RADIO` menus with 1-bit rotate commands, `F3`/`F4` (Keypad toggle, Bits refusal), atomic `Ctrl+Shift+L`/`R` transaction with `CALC_MEMORY` rollback, `Look` redraw tracking, `programmer-shift` capture state, updated `tests/standard_tests.c:11426-11465`, `docs/guide/keys.md`, `tests/test_public.py`, and full runtime/input/HC/DPI/`text_scale`/redraw/mutation tests. Done when: fresh build passes all 8 unittest suites with zero skips, negative mutations fail, `check_native.py "Programmer" "Programmer bits" "Programmer carry" "Programmer shift" --below-title` and `program_pages.py check .` pass, and the binding Claude Opus native visual judge returns `DESIGN: clean` on `programmer-shift-{light,dark}.png` and `programmer-shift-menu-{light,dark}.png`.

- [x] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/programmer-shift-{light,dark}.png`, `design/layout.json`, and `docs/design-proposals.md` with persistent `shift_arithmetic` (key 9 `»`/`ASR`) and `rotate_carry` (keys 30/31 `ROL`/`ROR` vs `RCL`/`RCR`) modes (reconciled with Oliver Grant's design direction `1798278062216699-f9183d`, never attributed to Derick), radio context menus with `Rotate left/right 1 bit through carry` (`Ctrl+Shift+L`/`R`) command items (resolving `IM_MENU_COMMAND` 33 px vs 32 px pitch in `docs/design-proposals.md` and HP-16C pointer ergonomics while keeping default `Programmer`/`Programmer bits`/`Programmer carry` frames unchanged), Bits-view `F3`/`F4` refusal copy, `Programmer shift` reference state (`80 Asr 1 =`, `RCL 1 =`, `Asr` pending in HEX, BYTE, Unsigned -> `80`, `Carry 1`), and interactive `F3`/`F4`/`>`/`L`/`R`/`Ctrl+Shift+L`/`Ctrl+Shift+R` parity. Done when: `python3 design/check_design.py`, `python3 scripts/design-lint.py`, `python3 -m unittest tests.test_check_design -v` (zero skips, covering persistent mode, pending-ring non-misrepresentation, radio checks across all 3 menus, Bits-view refusal, 1-bit rotate menu/chord, and negative mutations on `programmer-shift`), and the binding Claude Opus design visual judge return clean results on `programmer-shift-{light,dark}.png` at real size. Cheaper substitute: changing shift behavior unapproved in `src/programmer.c`, modifying default frames, adding new rows/colours, or leaving `design/calculator.html` without persistent mode or 1-bit rotate items. Source: `docs/reviews/01-calculator/D01-T02-s17.md` gap 5 and `docs/reviews/01-calculator/D01-T02-s37.md` gap 3.
- [x] Add `bool prog_shift_arith, prog_rotate_carry` to `Store` (`engine/store.h`) and encode/decode append-only extension `EXT_PROG_SHIFT = 0x50534831u` (`"PSH1"`, 1-byte bitmask, omitted when zero) in `engine/store.c`, keeping default v1 wire bytes identical and defaulting absent `EXT_PROG_SHIFT` to `false`, plus `store_file_save`/`store_file_load` integration tests (deferring full app close/reopen startup wiring to `D01 T02 §22`). Done when: `tests.test_engine.Engine.test_store` and `store_file` integration checks exit 0 with zero skips verifying all 4 bitmask combinations, reverting `(true,true) -> (false,false)`, default byte-for-byte compatibility, legacy v1 absent-tag decode, truncated/corrupt `EXT_PROG_SHIFT` quarantine (`FILE_RECOVERED`), and rejection of wrong length, value `> 3`, duplicate tag, reserved tag in opaque `extensions`, and `STORE_EXTENSIONS` overflow with `calc_live_bytes() == 0`. Cheaper substitute: bumping `VERSION` to 2, emitting `EXT_PROG_SHIFT` when both flags are false, omitting `store_file` integration or truncation tests, or accepting unvalidated extension bytes. Source: `docs/reviews/01-calculator/D01-T02-s17.md` gap 5.
- [x] Implement `ProgUi.shift_arithmetic` and `ProgUi.rotate_carry` (`src/standard.h`), `prog_effective_key`/`prog_key_label`/extended `prog_key_name` (`src/programmer.c:86-94`), `IM_MENU_RADIO` menus with `F3`/`F4` hints and 1-bit rotate-through-carry commands (`Ctrl+Shift+L`/`R`), radio selection executing `run_prog_key` while `F3`/`F4` toggle non-mutatingly on Keypad and refuse in Bits view or error state, atomic staged `Ctrl+Shift+L`/`Ctrl+Shift+R` transaction (`Prog staged = a->prog;`) with zero history eviction on `CALC_MEMORY` (tested at each allocation with 1,000 history entries), `Look`/`look()`/`ask()` tracking (`src/standard.c`), `programmer-shift`, `programmer-rol-menu`, and `programmer-ror-menu` captures (`src/capture.c`), updated `tests/standard_tests.c:11401-11404,11426-11465,11506-11511`, live `programmer_to_store` -> `store_file_save` -> `store_file_load` -> `programmer_from_store` round-trip across all 4 combinations and reset, updated `docs/guide/keys.md` and `tests/test_public.py` `READ`/`TAKES` hashes, and cross-references to `D01 T02 §22` (including symlinks/junctions) and `D01 T02 §23`. Done when: the zero-skip checkpoint passes all 8 unittest suites (`test_engine`, `test_store`, `test_standard`, `test_redraw`, `test_surface`, `test_check_design`, `test_check_native`, `test_public`), negative mutations fail when mode dispatch, `EXT_PROG_SHIFT` persistence, or checked-state/label rendering is removed, `tools/check_native.py "Programmer" "Programmer bits" "Programmer carry" "Programmer shift" --below-title` and `program_pages.py check .` exit 0, all three expanded menus pass min-width (`400 DIP`) x `225%` `text_scale` x DPI `100`-`300` checks (non-clipping labels/hints, radio state, separator, >= 32 DIP targets), and Claude Opus native visual judge returns `DESIGN: clean` on `programmer-shift-{light,dark}.png`, `programmer-shift-menu-{light,dark}.png`, `programmer-rol-menu-{light,dark}.png`, and `programmer-ror-menu-{light,dark}.png`. Cheaper substitute: forcing menu reopening, mutating `pending` on `F3`/`F4`, evicting history on partial `Ctrl+Shift+L`/`R`, omitting live `programmer_to_store`/`programmer_from_store` round-trip, leaving `tests/standard_tests.c:11426-11465` contradictory, or allowing `unittest` skips. Source: `docs/reviews/01-calculator/D01-T02-s17.md` gap 5 and `docs/reviews/01-calculator/D01-T02-s37.md` gap 3.
- [x] Commit: `calculator: programmer persistent shift mode`

**Test checkpoint:** `bosun run -- python3 ../SDK/tools/app_build.py . --no-test && IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -c "import subprocess,sys; r=subprocess.run([sys.executable,'-m','unittest','tests.test_engine.Engine.test_engine','tests.test_engine.Engine.test_store','tests.test_engine.Engine.test_standard','tests.test_engine.Engine.test_redraw','tests.test_surface','tests.test_check_design','tests.test_check_native','tests.test_public','-v'],capture_output=True,text=True); print(r.stdout); print(r.stderr,file=sys.stderr); sys.exit(1 if r.returncode or 'skipped=' in r.stderr else 0)" && python3 design/check_design.py && python3 scripts/design-lint.py && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 tools/check_native.py "Programmer" "Programmer bits" "Programmer carry" "Programmer shift" --below-title && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 ../SDK/tools/program_pages.py check . && python3 scripts/todo-graph.py validate` exits 0 with zero skipped tests (`OK`, never `skipped=`).

> **Verified:** 2026-12-27 | §38 | 41becbf41e49a3b0ac278d79f468fadee2765b84
> **Review:** `docs/reviews/d01-t02-s38.json`

## 39. Scientific undo and redo commands

> **Started:** 2026-12-27T10:37Z

**Corrected 2026-12-27:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-27T10:30:49Z; its review chain is kept as `docs/reviews/01-calculator/D01-T02-s39-chain1.md`.

Scientific multilevel undo and redo currently expose keyboard shortcuts (`Ctrl+Z`, `Ctrl+Y`, and `Ctrl+Shift+Z`) documented in `docs/guide/keys.md`, with no visible Undo or Redo command chrome in the approved Scientific design. **Corrected 2026-12-27:** Oliver Grant authorized the design direction on 26 December 2026 (request `1798278062216699-f9183d`, never attributed to Derick) to update `design/` first and pass the binding Claude Opus visual judge at real size before building.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/scientific-light.png`, `design/frames/scientific-dark.png`, `design/frames/scientific-preview-light.png`, `design/frames/scientific-preview-dark.png`, `design/frames/scientific-error-light.png`, `design/frames/scientific-error-dark.png`, `design/frames/scientific-undo-light.png`, `design/frames/scientific-undo-dark.png`, `design/layout.json`, `docs/design-proposals.md`.
**Job:** let the user discover and invoke Scientific Undo and Redo with accessible names, shortcut labels, and live enabled states.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned Impossible SDK (`sdk.json` commit `cb57503a1a53c815fe0ec3316514547330b5e444`), single Windows UI thread with no background threads and no filesystem, registry, or persistent Store writes (in-memory undo/redo stacks only; zero symlink/junction or external file operations); mixed DPI from 100 to 300 percent, live Windows text scaling through 225 percent, and Light, Dark, and all four Windows High Contrast palettes where enabled vs disabled Undo/Redo state is conveyed by `TextFillColorPrimary` vs `TextFillColorDisabled` (`IM_SLOT_COLOR_WINDOW_TEXT` vs `IM_SLOT_COLOR_GRAY_TEXT` in High Contrast), focus skip, and tooltip/menu state rather than colour alone; untrusted keyboard, pointer, touch, pen, regional, clipboard, and history inputs, held/repeated activations, Escape/pointer-leave/blur/DPI/theme/page-switch cancellation, pre-commit `CALC_MEMORY` refusal vs post-commit presentation fallback during `scientific_restore_undo`/`scientific_restore_redo` (snapshot capture, `calculator_row` angle rebuild, and `scientific_present` formatting/preview fallback), disabled-button activation refusal, keyboard focus reconciliation on every availability change (paste, recall, branching edit, and last-entry consumption), docked and narrow overlay History/Memory pane focus precedence and `last_action_was_memory` consistency across toolbar/menu/shortcut routes; partial vs full redraw parity (`test_redraw`), key-guide hash parity (`tests.test_public`), refreshed `docs/screenshots/scientific-{light,dark}.png` (`program_pages.py check .`), interactive `design/calculator.html` parity, and live Windows UIA client assertions assigned to `D01 T02 §23`.

**Grounded design (2026-12-27, folding chain-1 plan review findings 1 to 13):**

- **Unified Undo/Redo command-routing policy (Finding 1, P1):** define ONE shared policy (`scientific_undo_enabled` / `scientific_redo_enabled`) across toolbar buttons, Scientific `ResultMenu`, and keyboard shortcuts so toolbar/menu Undo NEVER reverses a different operation than `Ctrl+Z`: while `a->pane.open && a->pane.has_focus`, History/Memory pane owns `Ctrl+Z` and suppresses `Ctrl+Y`/`Ctrl+Shift+Z`, and both `SCI_UNDO` and `SCI_REDO` (toolbar and menu) are disabled; while `a->pane.open && !a->pane.has_focus && a->pane.last_action_was_memory`, `Ctrl+Z` owns the pending Memory `M+`/`M-` undo and Scientific `SCI_UNDO` (toolbar and menu) is disabled (never mutating the Scientific expression behind Memory's back) until `Ctrl+Z` undoes the memory update or a Scientific edit clears `last_action_was_memory`, whereas `SCI_REDO` stays enabled when `scientific_can_redo(a)` (matching `Ctrl+Y`/`Ctrl+Shift+Z`, which clears `last_action_was_memory` on redo); when `!a->pane.has_focus && !a->pane.last_action_was_memory && !scientific_can_undo(a)`, `SCI_UNDO` is disabled while `Ctrl+Z` retains its `§34` empty-stack fallback to `side_pane_undo(window)`. Test both Scientific expression AND Memory values after toolbar, menu, and shortcut routes in every state.
- **Pre-commit `CALC_MEMORY` refusal vs post-commit presentation fallback (Finding 3, P2):** explicitly separate Stage 1 pre-commit refusal (`scientific_capture_undo` and `calculator_row` angle rebuild in `src/scientific.c:288-305`, leaving stacks, expression, `shown`, enabled states, and focus unchanged with `calc_error_text(CALC_MEMORY)` and succeeding on retry) from Stage 3 post-commit presentation fallback (`scientific_present` at `src/scientific.c:572-617`, where formatting OOM preserves the committed stacks/state and renders the exact non-blank `a->sci.display` fallback, and preview OOM cleanly leaves preview empty with intact expression). Inject allocation failures at BOTH stages via button and menu activation and verify displayed text, stacks, focus, notification, and subsequent retry.
- **Universal focus reconciliation on availability changes (Finding 4, P2):** add central `scientific_reconcile_focus(Calculator *a)` called after every event/mutation that can change `SCI_UNDO`/`SCI_REDO` availability (undo, redo, paste `Ctrl+V`, History/Memory recall, branching edits, `last_action_was_memory`, `pane.has_focus`, page switch): whenever `a->page == SCIENTIFIC_PAGE && (a->focus == SCI_UNDO || a->focus == SCI_REDO) && !calculator_enabled(a, a->focus)`, advance focus via `traverse(a, false, false)`. Test forward and reverse traversal, focus visibility, and subsequent keyboard activation across paste, recall, branching edit, and last-entry consumption.
- **Page-specific `ResultMenu` rebuild, 4-row measurement, index dispatch, and menu-open shortcut ownership (Findings 5 & 6, P2):** replace `ResultMenu.copy` with `im_menu_item items[4]; size_t item_count;` in `src/standard.h` (updating `tests/standard_tests.c:3667,8416` to `items[0].disabled`); rebuild/rebind on every `prepare(im_window *w)` in `src/clipboard.c` (4 items on `SCIENTIFIC_PAGE`: `Copy` `Ctrl+C`, `IM_MENU_SEPARATOR`, `Undo` `Ctrl+Z` `IM_ICON_UNDO`, `Redo` `Ctrl+Y` `IM_ICON_REDO`; 1 item `Copy` `Ctrl+C` on Standard, Small, and Programmer), measuring all `item_count` rows with `im_menu_row rows[4]`, dispatching index 0/2/3 in `execute()` with disabled-item refusal, expanding `Look.entry` across all items, and testing both page-switch directions (`Standard <-> Scientific`, `Programmer <-> Scientific`), menu allocation failure, dismissal, and focus restoration to `RESULT`. In `src/standard.c:calculator_event`, route open `ResultMenu` input BEFORE pane `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` handling so an open Scientific `ResultMenu` owns all three shortcuts: suppress repeats/held keys, close the menu, refresh/check live availability, execute only when enabled (refusing without leaking into pane undo when disabled, including empty stack or `last_action_was_memory`), and restore focus to `RESULT`.
- **Dynamic disabled-reason and operation-aware tooltip/help + `Ctrl+Shift+Z` + `Ctrl+K` preservation (Findings 7 & 13, P2/P3):** record a fixed-size operation label (`char action[24]`, zero heap allocation, e.g. `"typing"`, `"calculation"`, `"paste"`, `"recall"`, `"angle change"`, `"clear"`, `"delete"`, `"page switch"`) on `SciUndo`, and format dynamic tooltip/help strings (`scientific_command_tooltip` in `src/scientific.c` and matching HTML `title`/`aria-description`) that (a) expose `Ctrl+Z` for Undo and `Ctrl+Y, Ctrl+Shift+Z` for Redo, (b) name the operation to reverse/reapply when enabled (`"Undo <op> (Ctrl+Z)"` / `"Redo <op> (Ctrl+Y, Ctrl+Shift+Z)"`), and (c) distinguish disabled causes (`"Undo (Ctrl+Z): Nothing to undo"`, `"Undo (Ctrl+Z): History and memory has focus"`, `"Undo (Ctrl+Z): Recent memory update owns Ctrl+Z"`, `"Redo (Ctrl+Y, Ctrl+Shift+Z): Nothing to redo"`, `"Redo (Ctrl+Y, Ctrl+Shift+Z): History and memory has focus"`), updating immediately on focus/stack changes and verifying `Ctrl+K` still inserts Scientific `π`.
- **Four golden Scientific reference states + two native overlay states + full owning-file build order + UIA XREF (Findings 8, 9, 10, 11, 12):** place `Undo` (`SCI_UNDO`, `x = width - 128`, `40 x 36`, `radius = 4`, `IM_BUTTON_SUBTLE`, `IM_ICON_UNDO` `0xE7A7` / `icons/regular/Undo.20.svg` 18x18 `IM_ICON_GRID_20`, `RowItem.name = "Undo"`) and `Redo` (`SCI_REDO`, `x = width - 86`, `40 x 36`, `radius = 4`, `IM_BUTTON_SUBTLE`, `IM_ICON_REDO` `0xE7A6` / `icons/regular/Redo.20.svg` 18x18 `IM_ICON_GRID_20`, `RowItem.name = "Redo"`) right before `History and memory` (`x = width - 44`) in Scientific's existing 40 px first row (`FirstRow.items[12]` in `src/window.h`, `needed = right + 132` in `src/window.c:calculator_row`, disabled `IM_DISABLED` and `p->colors.disabled` on buttons and paired `"symbol"` items in `src/paint.c:first_row`). Wire pinned-SDK `im_tooltip` (`controls/tooltip.h`, `IM_TOOLTIP_PLACE_BOTTOM`, 1000 ms / 400 ms / 5000 ms, scheduled via `calculator_schedule_next` and ticked in `calculator_tick`, dismissed on press/leave/`Escape`/`Ctrl`/blur/DPI/theme/page/menu-open, tracked in `Look`). Add `Scientific undo` (both `Undo` and `Redo` enabled after undoing `=` on `sin(30)+√(16)×2^3`, editing state with `= 32.5` preview) to `design/calculator.html`, `design/SPEC.md` Acceptance table, `design/frames/scientific-undo-{light,dark}.png`, `design/layout.json`, and `src/capture.c` so `tools/check_native.py "Scientific" "Scientific preview" "Scientific error" "Scientific undo" --below-title` checks all 4 golden pairs (8 frames, 4 layouts); add `scientific-undo-tooltip` and `scientific-result-menu` native capture states in `src/capture.c` (with `layout.json` geometry metadata for tooltip bounds/text and menu items/bounds/hints) verified by automated non-overlap, DPI 100 to 300%, text-scale 100 to 225%, and 4 High Contrast palette tests in `tests/standard_tests.c` plus binding Claude Opus native visual judge across all 6 Light/Dark pairs (12 frames). Explicitly list every owning file in dependency order in `**Build order:**`, include regression checks on Standard, Programmer, and Small, assign live Windows UIA client verification to `D01 T02 §23` (`-> XREF: D01 T02 §23`), and keep the zero-skip candidate-built checkpoint including `test_redraw` and negative mutations.

**Build order:**

1. Update `design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-{light,dark}.png`, `design/frames/scientific-preview-{light,dark}.png`, `design/frames/scientific-error-{light,dark}.png`, `design/frames/scientific-undo-{light,dark}.png`, and `design/layout.json` with first-row Undo/Redo buttons, SDK-verified `Undo.20`/`Redo.20` SVGs, interactive `S.sciUndo`/`S.sciRedo` stack with operation labels + `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` + `Ctrl+K`, dynamic tooltips/disabled reasons, and 4-item Scientific result context menu. Done when: `python3 design/check_design.py`, `python3 design/check_design.py --symbols --pinned`, `python3 scripts/design-lint.py`, `tests.test_check_design` (interactive + negative mutations, zero skips), and the binding Claude Opus visual judge return clean results on all 4 golden state pairs at real size.
2. Update `src/window.h` (`FirstRow.items[12]`), `src/standard.h` (`SCI_UNDO`/`SCI_REDO`, `ResultMenu.items[4]`/`item_count`, `SciUndo.action[24]`, `im_tooltip` state), `src/window.c` (`calculator_row` with `needed = right + 132`), `src/scientific.c` (`scientific_undo_enabled`/`scientific_redo_enabled`, `scientific_command_tooltip`, `scientific_reconcile_focus`, Stage 1 vs Stage 3 `CALC_MEMORY` separation), `src/paint.c` (`first_row` disabled buttons and `"symbol"` items + tooltip paint), `src/clipboard.c` (page-specific `ResultMenu` rebuild, 4-row measure, index dispatch, disabled refusal, alloc failure), `src/standard.c` (`Look`/`look()`/`ask()` tracking, `ResultMenu` shortcut priority ahead of pane handler, tooltip scheduling/dismissal, focus reconciliation on every availability change, pane-focus-clearing press refusal), and `src/capture.c` (`scientific-undo`, `scientific-undo-tooltip`, `scientific-result-menu`). Done when: `app_build.py . --no-test` succeeds cleanly with Standard, Programmer, and Small unchanged.
3. Update `docs/guide/keys.md`, `docs/screenshots/scientific-{light,dark}.png`, `tests/test_public.py` (`READ`/`TAKES` hashes), `tests/standard_tests.c` (unified routing, Stage 1/3 OOM, focus reconciliation across paste/recall/branching/last-entry, page-switch menu rebuild & shortcuts, dynamic tooltips & `Ctrl+K`, DPI 100-300%, `text_scale` 100-225%, 4 HC palettes, `test_redraw`, Standard/Programmer/Small regressions), and `tests/test_check_design.py` (interactive + negative mutations). Done when: the full zero-skip checkpoint passes all 8 unittest suites, native negative mutations fail and clean rebuild passes, `tools/check_native.py "Scientific" "Scientific preview" "Scientific error" "Scientific undo" --below-title` and `program_pages.py check .` pass, `todo-graph.py validate` exits 0, and Claude Opus native visual judge returns `DESIGN: clean` on all 6 Light/Dark capture pairs.

- [ ] Update `design/SPEC.md`, `design/calculator.html`, `design/frames/scientific-{light,dark}.png`, `design/frames/scientific-preview-{light,dark}.png`, `design/frames/scientific-error-{light,dark}.png`, `design/frames/scientific-undo-{light,dark}.png`, and `design/layout.json` with Scientific first-row `Undo` (`IM_ICON_UNDO` / `icons/regular/Undo.20.svg`) and `Redo` (`IM_ICON_REDO` / `icons/regular/Redo.20.svg`) buttons right before `History and memory`, interactive `S.sciUndo`/`S.sciRedo` stack with operation labels, `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` (preserving `Ctrl+K` for `π`), dynamic operation-aware and disabled-reason tooltips (`"Undo <op> (Ctrl+Z)"`, `"Redo <op> (Ctrl+Y, Ctrl+Shift+Z)"`, empty-stack vs pane-focus vs memory-`Ctrl+Z` reasons), and 4-item Scientific result context menu (`Copy`, separator, `Undo`, `Redo`), following Oliver Grant's design direction `1798278062216699-f9183d` (never attributed to Derick). Done when: `python3 design/check_design.py`, `python3 design/check_design.py --symbols --pinned`, `python3 scripts/design-lint.py`, `python3 -m unittest tests.test_check_design -v` (zero skips), and the binding Claude Opus visual judge return clean results on all 4 golden state pairs at real size. Cheaper substitute: adding unapproved chrome to `src/scientific.c`, inventing local SVGs instead of SDK `Undo.20`/`Redo.20`, adding a new row that moves keys, omitting `Scientific undo` frames, or omitting `calculator.html` interactivity. Source: `docs/reviews/01-calculator/D01-T02-s34.md` gap 6.
- [ ] Implement owning-layer changes across `src/window.h` (`FirstRow.items[12]`), `src/standard.h` (`SCI_UNDO`/`SCI_REDO`, `ResultMenu.items[4]`/`item_count`, `SciUndo.action[24]`, `im_tooltip` state), `src/window.c` (`calculator_row` reserving `needed = right + 132`), `src/scientific.c` (unified `scientific_undo_enabled`/`scientific_redo_enabled` matching `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` including `last_action_was_memory`, Stage 1 pre-commit `CALC_MEMORY` refusal vs Stage 3 post-commit presentation fallback, `scientific_command_tooltip`, `scientific_reconcile_focus`), `src/paint.c` (disabled `IM_DISABLED` and `p->colors.disabled` on buttons and paired `"symbol"` items + tooltip paint), `src/clipboard.c` (page-specific `ResultMenu` rebuild on every `prepare()`, 4-row measure, index 0/2/3 dispatch with disabled refusal, alloc-failure safety), `src/standard.c` (`Look`/`look()`/`ask()` tracking across buttons/tooltip/4-row menu, open `ResultMenu` intercepting `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` ahead of pane handling with repeat suppression and focus restore to `RESULT`, tooltip scheduling/dismissal, pane-focus-clearing press refusal on disabled buttons, focus reconciliation on every availability change), `src/capture.c` (`scientific-undo`, `scientific-undo-tooltip`, `scientific-result-menu`), `docs/guide/keys.md`, `tests/test_public.py` (`READ`/`TAKES` hashes), refreshed `docs/screenshots/scientific-{light,dark}.png`, and UIA cross-reference to `D01 T02 §23` (`-> XREF: D01 T02 §23`). Done when: `app_build.py . --no-test` succeeds cleanly, `tools/check_native.py "Scientific" "Scientific preview" "Scientific error" "Scientific undo" --below-title` passes (8 frames, 4 layouts), `program_pages.py check .` passes, and Claude Opus native visual judge returns `DESIGN: clean` on all 6 Light/Dark pairs (`scientific`, `scientific-preview`, `scientific-error`, `scientific-undo`, `scientific-undo-tooltip`, `scientific-result-menu`). Cheaper substitute: keeping cached 1-row `ResultMenu`, letting toolbar Undo diverge from `Ctrl+Z` under `last_action_was_memory`, leaving `im_tooltip` unscheduled or static, stranding focus after paste/recall/branching edits, letting menu shortcuts leak into pane undo, or omitting `docs/guide/keys.md` / screenshot updates. Source: `docs/reviews/01-calculator/D01-T02-s34.md` gap 6.
- [ ] Add regression tests in `tests/standard_tests.c` (updating `items[0].disabled` at lines `3667` and `8416`) and `tests/test_check_design.py` verifying unified routing (expression AND Memory values across toolbar, menu, and shortcut routes for empty stack, pane focus, and `last_action_was_memory`), Stage 1 pre-commit `CALC_MEMORY` refusal AND Stage 3 post-commit presentation fallback with retry, `scientific_reconcile_focus` across paste/recall/branching edit/last-entry consumption (forward/reverse traversal and visibility), `ResultMenu` rebuild in both page-switch directions (`Standard <-> Scientific`, `Programmer <-> Scientific`) plus menu alloc failure and open-menu `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z` ownership/repeat suppression, dynamic operation-aware and disabled-reason tooltips (plus `Ctrl+K` preserving `π`), DPI 100 to 300%, `text_scale` through 225% (no heading/button overlap), Light/Dark/4 High Contrast themes, `test_redraw` full-vs-partial parity, Standard/Programmer/Small regressions, and native negative mutation proofs (removing Undo/Redo activation, pane-focus/`last_action_was_memory` disabling, and tooltip/menu shortcut exposure). Done when: the full zero-skip checkpoint passes all 8 unittest suites (`test_engine`, `test_store`, `test_standard`, `test_redraw`, `test_surface`, `test_check_design`, `test_check_native`, `test_public`), native negative mutations fail with clean rebuild passing afterwards, and `python3 scripts/todo-graph.py validate` exits 0. Cheaper substitute: testing keyboard shortcuts only, skipping Stage 1/3 OOM separation or High Contrast / 225% `text_scale` checks, or allowing `unittest` skips. Source: `docs/reviews/01-calculator/D01-T02-s34.md` gap 6.
- [ ] Commit: `calculator: scientific undo and redo commands`

**Test checkpoint:** `bosun run -- python3 ../SDK/tools/app_build.py . --no-test && IMPOSSIBLE_BUILD=build/linux PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" bosun run -- python3 -c "import subprocess,sys; r=subprocess.run([sys.executable,'-m','unittest','tests.test_engine.Engine.test_engine','tests.test_engine.Engine.test_store','tests.test_engine.Engine.test_standard','tests.test_engine.Engine.test_redraw','tests.test_surface','tests.test_check_design','tests.test_check_native','tests.test_public','-v'],capture_output=True,text=True); print(r.stdout); print(r.stderr,file=sys.stderr); sys.exit(1 if r.returncode or 'skipped=' in r.stderr else 0)" && python3 design/check_design.py && python3 design/check_design.py --symbols --pinned && python3 scripts/design-lint.py && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 tools/check_native.py "Scientific" "Scientific preview" "Scientific error" "Scientific undo" --below-title && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 ../SDK/tools/program_pages.py check . && python3 scripts/todo-graph.py validate` exits 0 with zero skipped tests (`OK`, never `skipped=`).

## 40. Pending clipboard retry indicator

`D01 T02 §35` keeps the approved surface unchanged (`Surface: no`) while retrying busy clipboard requests asynchronously for up to 1.5 seconds. Adding a delayed, unobtrusive pending-retry indicator with an `Escape` cancellation hint alters `design/SPEC.md` and needs operator approval first.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/standard-light.png`, `design/frames/standard-dark.png`, `docs/design-proposals.md`.
**Job:** let the user see that a clipboard copy or paste retry is pending and that `Escape` cancels it without clearing the operand.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent, Light, Dark, and High Contrast themes, fast uncontended clipboard completion (must never flash), and accessible notification deduplication.

**Build order:**

1. Approve delayed pending-retry indicator placement, wording, delay threshold, and `Escape` hint in `design/SPEC.md`. Done when: operator approval is recorded in `docs/design-proposals.md` and `design/SPEC.md`.
2. Render the approved delayed indicator in `src/paint.c` and `src/programmer.c` without disturbing the expression or operand, clearing immediately on completion, failure, or cancellation without repeated `im_host_announce` events. Done when: `standard-tests` and `check_native.py` verify appearance, removal, and zero flash on fast completion across Light, Dark, and High Contrast themes.

- [ ] Obtain operator approval and update `design/SPEC.md` with exact placement, wording, delay threshold, and contrast cue for the pending clipboard retry indicator and `Escape` hint. Done when: operator approval is recorded in `docs/design-proposals.md` and `design/SPEC.md`. Cheaper substitute: adding unapproved chrome to `src/paint.c`. Source: `docs/reviews/01-calculator/D01-T02-s35.md` finding 8.
- [ ] Render the approved delayed indicator in `src/paint.c` and `src/programmer.c` preserving the expression and operand, removing it immediately on completion, failure, or cancellation with zero repeated announcements. Done when: `tests.test_engine.Engine.test_standard` and `python3 tools/check_native.py "Standard" --below-title` exit 0. Cheaper substitute: showing an indicator immediately on uncontended operations or announcing every retry tick.
- [ ] Commit: `calculator: pending clipboard retry indicator`

**Test checkpoint:** `python3 -m unittest tests.test_engine.Engine.test_standard` and `python3 tools/check_native.py "Standard" --below-title` exit 0.

## 41. Cause-specific clipboard paste refusal notices

`D01 T02 §35` reports the approved generic `"Paste unavailable"` message across materially different paste failures. Distinguishing unavailable, changed-during-retry, and oversized clipboard contents with actionable accessible guidance alters `design/SPEC.md` and needs operator approval first.

**Phase:** 99
**Needs:** display-session
**Surface:** yes

Heliograph: 1798278062216699-f9183d

**Corrected 2026-12-26:** Design direction decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d (never attributed to Derick): follow `design/SPEC.md` and its tokens, Windows 11 Calculator where silent, otherwise the quietest form with no new colour, no new row moving keys, secondary text style, hit targets at least 32 DIP, and Light, Dark, and High Contrast; update `design/SPEC.md`, `design/calculator.html`, `design/frames/` and `design/layout.json` first, run the Claude Opus visual judge at real size, repair findings, then build.
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/standard-light.png`, `design/frames/standard-dark.png`, `docs/design-proposals.md`.
**Job:** tell the user why a clipboard paste was refused (unavailable, changed during retry, or oversized) with an actionable recovery cue.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent, Light, Dark, and High Contrast themes, localized wording length, and single-announcement accessible delivery.

**Build order:**

1. Approve exact cause-specific paste refusal wording in `design/SPEC.md` (unavailable, changed, oversized). Done when: operator approval is recorded in `docs/design-proposals.md` and `design/SPEC.md`.
2. Map `IM_CLIPBOARD_ERR_CHANGED` and `IM_CLIPBOARD_ERR_TOO_LARGE` in `src/clipboard.c` to the approved copy and verify single accessible delivery. Done when: `standard-tests` and `check_native.py` verify each distinct refusal message and single `im_host_announce` delivery across Light, Dark, and High Contrast themes.

- [ ] Obtain operator approval and update `design/SPEC.md` with exact wording for unavailable, changed, and oversized clipboard paste refusal notices. Done when: operator approval is recorded in `docs/design-proposals.md` and `design/SPEC.md`. Cheaper substitute: replacing approved messages unapproved in `src/clipboard.c`. Source: `docs/reviews/01-calculator/D01-T02-s35.md` gap 3.
- [ ] Map `IM_CLIPBOARD_ERR_CHANGED` and `IM_CLIPBOARD_ERR_TOO_LARGE` in `src/clipboard.c` to the approved cause-specific paste refusal notices while retaining single accessible delivery and unchanged calculation state. Done when: `tests.test_engine.Engine.test_standard` and `tests.test_window.Window.test_clipboard_isolated` verify distinct notices and single `im_host_announce` events per refusal. Cheaper substitute: keeping the generic message for all paste errors or announcing retries repeatedly.
- [ ] Commit: `calculator: cause-specific clipboard paste refusal notices`

**Test checkpoint:** `python3 -m unittest tests.test_engine.Engine.test_standard tests.test_window.Window.test_clipboard_isolated` exits 0.

## 42. Scientific combined exact and approximate preview

`D01 T02 §33` displays one formatted preview result prefixed with `= ` in the existing 24 px secondary `.expr` line while editing. Qalculate! can present fractional and approximate forms together when space allows (for example `1/3`, `√2`, `π`). Adding a combined exact-and-approximate preview changes the approved `design/SPEC.md` surface and requires operator approval before implementation.

**Phase:** 99
**Needs:** operator
**Surface:** yes

**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/scientific-preview-light.png`, `design/frames/scientific-preview-dark.png`, `docs/design-proposals.md`.
**Job:** show both exact fractional/symbolic and approximate decimal forms for a Scientific preview when space allows, without moving keys or adding a row.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI 100 to 300 percent, live text scaling through 225 percent, Light, Dark, and High Contrast themes, long-expression truncation, and pure-C zero-float engine portability.

**Build order:**

1. Approve exact dual-form preview layout, separator, and narrow-width fallback in `design/SPEC.md`, `design/calculator.html`, frames, and `design/layout.json`. Done when: operator approval is recorded and Claude Opus visual judge returns `DESIGN: clean`.
2. Extend `sci_preview` presentation to format exact and approximate forms when approved and space permits. Done when: `standard-tests` and `check_native.py` verify `1/3`, `√2`, and `π` across Light, Dark, and High Contrast themes without moving keys.

- [ ] Obtain operator approval and update `design/SPEC.md`, `design/calculator.html`, `design/frames/`, and `design/layout.json` for dual exact-and-approximate preview presentation (covering `1/3`, `√2`, `π`, and narrow fallback without moving keys). Done when: `design/check_design.py`, `scripts/design-lint.py`, and Claude Opus visual judge return clean results. Cheaper substitute: adding dual text in `src/scientific.c` without design approval. Source: `docs/reviews/01-calculator/D01-T02-s33.md` completion gap 7.
- [ ] Implement approved dual exact-and-approximate preview rendering in `src/scientific.c` and `src/paint.c` gated by the existing `live_preview` setting and 80 ms budget. Done when: `tests.test_engine.Engine.test_standard` and `tools/check_native.py` verify `1/3`, `√2`, and `π` across Light, Dark, and High Contrast themes with stationary keys. Cheaper substitute: appending unapproved parentheses to `= <value>`.
- [ ] Commit: `calculator: scientific combined exact and approximate preview`

**Test checkpoint:** `python3 design/check_design.py && python3 scripts/design-lint.py && python3 tools/check_native.py "Scientific" "Scientific preview" --below-title && python3 -m unittest tests.test_engine.Engine.test_engine tests.test_engine.Engine.test_standard` exits 0.

## 43. Host comparative benchmark against Qalculate!

`D01 T02 §33` ships the symmetric persistent-pipe benchmark harness (`tools/bench_sci_preview.py` and `tools/sci_preview_bench.c`) with deadline-bounded reads and numeric answer validation. On this unattended host `qalc` is not installed (`apt-cache policy qalc` reports `Installed: (none)`), and installing third-party software outside the repository requires operator approval under `local-tool-safety`.

**Phase:** 99
**Needs:** operator
**Surface:** no
**Threat model:** Local benchmark host executing Calculator's pure-C persistent-pipe host (`tools/sci_preview_bench.c`) and installed `qalc` (`qalc -t`) on the identical 10-expression corpus with answer validation and per-line deadline timeouts; no injected GUI input and no production code changes.

**Build order:**

1. Install `qalc` on an operator-approved benchmark host and run `tools/bench_sci_preview.py`. Done when: `tools/bench_sci_preview.py` exits 0 reporting both Calculator and Qalculate! persistent-pipe median and worst-case timings plus Calculator UI worst-case `< 100 ms`.
2. Record the verified comparative timings and confirm `tests.test_bench_sci_preview` exits 0. Done when: live Qalculate! timings are recorded alongside Calculator's timings with validated answers.

- [ ] Install `qalc` on an operator-approved benchmark host (`sudo apt install qalc` or equivalent) and run `python3 tools/bench_sci_preview.py` so both Calculator and Qalculate! execute the identical 10-expression corpus through `_run_persistent_pipe` with validated answers. Done when: `tools/bench_sci_preview.py` exits 0 reporting both Calculator and Qalculate! persistent-pipe median and worst-case timings plus Calculator UI worst-case `< 100 ms`. Cheaper substitute: skipping Qalculate! installation or running non-equivalent process-startup workloads. Source: `docs/reviews/01-calculator/D01-T02-s33.md` reconciliation 3 gap 3.
- [ ] Record the verified comparative timings in `docs/reviews/01-calculator/D01-T02-s33.md` or a benchmark note and confirm `tests.test_bench_sci_preview` exits 0. Done when: `python3 -m unittest tests.test_bench_sci_preview -v` and `python3 tools/bench_sci_preview.py` exit 0 with live Qalculate! measurements recorded. Cheaper substitute: claiming comparative speed without recorded Qalculate! output.
- [ ] Commit: `tools: record live Qalculate comparative benchmark for scientific preview`

**Test checkpoint:** `python3 -m unittest tests.test_bench_sci_preview -v && PATH="$PATH:/mnt/c/Python314:/mnt/c/Windows/System32" python3 tools/bench_sci_preview.py` exits 0.

## 44. Direct pointer and touch single-bit rotate discovery

`D01 T02 §38` adds `Rotate left 1 bit through carry` (`Ctrl+Shift+L`) and `Rotate right 1 bit through carry` (`Ctrl+Shift+R`) inside the `ROL` and `ROR` context menus, which require right-click or a 450 ms touch hold to open. Providing direct visible discovery and execution in at most two ordinary taps without a timed hold alters `design/SPEC.md` and needs operator approval first.

**Phase:** 99
**Needs:** operator
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Pages" and "Acceptance", `design/frames/programmer-light.png`, `design/frames/programmer-dark.png`, `docs/design-proposals.md`.
**Job:** let pointer and touch users discover and run single-bit rotate-through-carry in at most two ordinary taps without a 450 ms timed hold.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned Impossible SDK; mixed DPI 100 to 300 percent, text scaling through 225 percent, Light, Dark, and all four Windows High Contrast palettes; mouse, pen, touch, and keyboard input without moving keys or regressing variable-count rotation or Ctrl+Shift+L/R.

**Build order:**

1. Obtain operator design approval and update `design/SPEC.md`, `design/calculator.html`, `design/frames/`, and `design/layout.json`. Done when: `design/check_design.py`, `scripts/design-lint.py`, and Claude Opus visual judge return clean results.
2. Implement the approved direct pointer and touch trigger preserving variable-count rotation and `Ctrl+Shift+L`/`R`. Done when: `tests.test_engine.Engine.test_standard` and `tools/check_native.py` pass across Light, Dark, and High Contrast themes without moving keys.

- [ ] Obtain operator approval and update `design/SPEC.md`, `design/calculator.html`, `design/frames/`, and `design/layout.json` for direct visible discovery and execution of single-bit rotate-through-carry in at most two ordinary taps without a 450 ms timed hold. Done when: `design/check_design.py`, `scripts/design-lint.py`, and Claude Opus visual judge return clean results. Cheaper substitute: adding an unapproved button or gesture without updating `design/SPEC.md`. Source: `docs/reviews/01-calculator/D01-T02-s38.md` reconciliation gap 3.
- [ ] Implement the approved trigger in `src/programmer.c` and tests in `tests/standard_tests.c` preserving variable-count rotation, `Ctrl+Shift+L`/`R`, persistent shift/rotate modes, and >= 32 DIP targets across DPI 100 to 300 percent and 225 percent text scale. Done when: `tests.test_engine.Engine.test_standard` and `tools/check_native.py` exit 0 with zero skips verifying at most two ordinary taps execute 1-bit rotate-through-carry without a timed hold. Cheaper substitute: keeping only the 450 ms touch hold context menu.
- [ ] Commit: `calculator: direct pointer and touch single-bit rotate discovery`

**Test checkpoint:** `python3 design/check_design.py && python3 scripts/design-lint.py && python3 tools/check_native.py "Programmer" "Programmer shift" --below-title && python3 -m unittest tests.test_engine.Engine.test_standard` exits 0.

## Verification

- The walk through every page passes by pointer, by touch and by keyboard.
- `python3 tools/check_native.py` passes for every state.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.
