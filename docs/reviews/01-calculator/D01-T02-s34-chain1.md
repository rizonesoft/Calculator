# Review findings: D01 T02 §34

## Plan self-check:

1. Each checklist item and `**Test checkpoint:**` fails on broken behavior: keeping only one undo slot fails 20-step undo/redo, omitting redo invalidation fails the new-input-after-undo test, dropping OOM rollback fails the `calc_fail_allocation` tests that assert existing undo/redo stacks survive, and wrong focus precedence fails pane-focused vs unfocused `Ctrl+Z`/`Ctrl+Y` tests.
2. Refusal and recovery are explicit: `scientific_capture_undo` returns `false` on `CALC_MEMORY` without modifying `a->sci`, undo, or redo; callers surface `calc_error_text(CALC_MEMORY)` and free partial snapshots via `scientific_free_snapshot`; no-op or failed edits call `scientific_free_snapshot` without committing.
3. No silent data loss or unowned side effects: two-phase capture/commit guarantees failed edits never corrupt existing undo or redo stacks, and ring eviction drops only the oldest entry past `SCI_UNDO_CAP = 32` while freeing its `Num` allocations.
4. External and CLI contracts are grounded against today's code: `src/standard.c:847` handles `Ctrl+Z` routing with `a->held['Z']` and `a->skip_text = true`, `tests/test_public.py` checks `WINDOW`, `READ`, and `TAKES` hashes against `docs/guide/keys.md`, and `review_pin.py --check` returned `ok`.
5. Paths, line numbers, and symbols match the repo: `src/standard.h:122` defines `SciUndo sci_undo`, `src/scientific.c:64-124` defines free/save/restore undo, `src/clipboard.c:252-273` and `src/side_pane.c:1135-1177` wrap paste and recall undo, and `tests/standard_tests.c` lines 5515, 5522, 5615, 5620, 5625, 5631, and 5642 assert `a.sci_undo`.
6. Backward compatibility is preserved: existing tests asserting the top undo snapshot are migrated to `scientific_undo_top(&a)` with all original invariants preserved; persisted Store format is unchanged because undo/redo history is in-memory only.
7. Edge cases are covered: `SCI_MAX_EXPRESSION` length expressions, UTF-8 caret restoration, empty undo/redo stacks, ring wrap-around past `SCI_UNDO_CAP = 32`, key repeat / held guards on `Ctrl+Z` and `Ctrl+Y`, and page switches while pane is open or closed.
8. Concurrency and locking: Scientific UI and its undo/redo stacks live strictly on the single Windows UI thread with no background worker writes, so no lock is required; atomic two-phase capture/commit prevents re-entrant partial state.
9. Cross-platform notes: pure C using `calc_alloc`/`calc_free` and `Num` copy/free helpers with no platform-specific paths or line-ending assumptions.
10. Filesystem and symlink safety: zero filesystem reads, writes, or link operations; all undo/redo state is in-memory only.
11. Five-part item rule: both checklist items name actions, backticked files/symbols, falsifiable `Done when:` conditions, `Cheaper substitute:` guards, and source citation (`docs/reviews/01-calculator/D01-T02-s16.md` gap 5).
12. Refusal and recovery paths: every `CALC_MEMORY` failure during capture, undo, or redo restores prior state intact, emits `calc_error_text(CALC_MEMORY)`, and is verified via `calc_fail_allocation`.
13. Threat model: updated `**Threat model:**` covers platform/single-thread model, untrusted keyboard/clipboard/history input, `SCI_MAX_EXPRESSION` and `CALC_MEMORY` allocation failure, absence of filesystem writes, and pane `Ctrl+Z` focus handoff/page switches.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: agy
- Writer model: gemini-pro-orchestrator-neon
- Run: 2026-12-26T00:14:59Z
- Candidate: b544d10108904f818f63e5b2cd54fd722a06b5ad
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: 5d619f2785ae0919

1. **P1.** Page switches can leave stale undo and redo history. §34 lines 1312, 1316 and 1319, design lines 38-41. Path: A user undoes a Scientific edit, changes the value in Standard, returns to Scientific and presses `Ctrl+Y`. Evidence: traced `src/window.c:172-191`, where `calculator_switch` replaces Scientific state through `sci_recall` outside every proposed capture point. Add `src/window.c` to scope, make successful operand transfers reversible and invalidate obsolete redo. Preserve both stacks on rejected transitions and test both outcomes.

2. **P2.** Reopening a finished expression bypasses the proposed edit transaction. §34 lines 1316-1317, design line 41. Path: A user presses Left after Equals or clicks the finished expression to correct it. Evidence: traced `src/scientific.c:481-490,745-749` and `engine/expr.c:523-536`. Reopening replaces `ans` with `prev_ans` and consumes the previous-answer state. Define and test undo and redo across keyboard and pointer reopening, including subsequent expressions using `ans`. Distinguish ordinary caret movement from state-changing reopening.

3. **P2.** The existing regression assertions cannot survive the proposed mechanical conversion. §34 line 1319, design line 44. Path: Ordinary typing follows a clear before a rejected paste or allocation failure. Evidence: traced `tests/standard_tests.c:5512-5522,5612-5643`. After typing `2+` or `4+4`, the newest snapshot cannot still contain `9+9` when every character records an edit. Capture the actual history immediately before refusal, verify both stacks remain identical, then undo through the intervening edits to recover `9+9`.

4. **P2.** Restoration does not guarantee exact error and presentation state. §34 lines 1316-1319, design lines 40-44. Path: A user corrects an invalid expression and undoes the correction under memory pressure. Evidence: traced `src/standard.h:28-39`, `src/scientific.c:119-138` and `engine/expr.c:779-785`. The existing snapshot omits `error_pos` and `has_error_pos`, and restoration recomputes them through an allocating evaluation that can fail. Capture both fields directly. Assert the restored error marker, finished state, previous-answer validity, previous angle, displayed result and visible caret after undo and redo.

5. **P2.** Angle changes lack a concrete transaction and failure proof. §34 line 1317, design line 41. Path: A user switches DEG/RAD through the Scientific header and undoes it. Evidence: traced `src/standard.c:257-269`. The angle changes in `activate`, outside the named Scientific key and press handlers, and row reconstruction can refuse the change. Specify capture there, commit only after row reconstruction succeeds, and test the indicator and subsequent trigonometric result in both directions.

6. **P2.** The acceptance tests permit incomplete edit coverage. §34 lines 1316-1320, design line 44. Path: Twenty digit edits pass while keypad functions, regional input, deletion, CE, Equals, paste or recall fail to record reversible edits. Evidence: traced `src/scientific.c:354-410,434-473`, `engine/layout.c:42-83`, `src/clipboard.c:252-273` and `src/side_pane.c:1135-1177`. Require a mixed sequence exercising each mutation route, including `Ctrl+K` for π, multibyte caret boundaries, maximum-length refusal, no-op preservation, branching after undo and exact eviction order. Verify that restoring Equals does not duplicate shared History entries.

7. **P2.** The fixed threat model omits supported input and transition paths. §34 line 1312. Path: Users paste external clipboard content, recall stored expressions, switch pages and encounter allocation failure during restoration. Evidence: traced `src/clipboard.c:252-273`, `src/side_pane.c:1135-1177`, `src/window.c:172-191` and `src/scientific.c:124-128`. Incorporate the design's proposed expansion at line 38 into the committed model and explicitly cover restoration failures, malformed external input and refused transitions. Require failure injection during both answer copies with populated undo and redo stacks.

8. **P2.** The test checkpoint cannot establish that the candidate was exercised. §34 line 1323. Path: A developer runs the documented checkpoint in a fresh checkout or against an older build. Evidence: ran `python3 -B -m unittest tests.test_engine.Engine.test_standard` and received `KeyError: 'IMPOSSIBLE_BUILD'`. `tests/test_engine.py:12-26` also skips unsupported hosts and launches existing executables. Specify a fresh candidate build, its `IMPOSSIBLE_BUILD` directory, Windows or WSL execution, a mandatory non-skipped result and the public shortcut documentation tests.

9. **P3.** The competitive editing target is missing. §34 lines 1316-1320. The strongest alternative for this workflow is Qalculate! Add `Ctrl+Shift+Z` as a redo alias alongside `Ctrl+Y`, preserve one-action reversal of compound insertions and recalls, and test immediate recovery of the visible editing position in long expressions. Document both redo shortcuts and their pane-focus behaviour.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention
