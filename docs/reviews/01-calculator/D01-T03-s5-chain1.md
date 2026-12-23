# D01 T03 §5: Drift check and automatic repair

## Plan self-check:

1. Yes. A broken link stops the build with its name, and the hosted repair of an old part of the page is shown by a commit of its own.
2. The repair refuses a tree that moved, leaves it as it was and keeps one issue open that says what a person has to do.
3. None known. The tests here hold only what the SDK cannot know.
4. `program-repair.yml` and `program-site.yml` exist in the SDK and Sudoku calls both.
5. `.github/workflows/site.yml` and `tests/test_public.py` exist in this build.
6. No stored data and no setting.
7. A page without marks, a part that is there twice and a missing file are refused by the SDK's tests.
8. The repair pushes only onto the commit it read, so a push in between makes it stop.
9. It runs on GitHub's machines alone.
10. The workflows name no secret, and each job has only the rights it needs.
11. Yes, each item has its action, path, `Done when:` and substitute.
12. A failed repair is tried again the next day, or by hand.
13. Yes: runners, rights, pull requests and two writers.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T10:11:22Z
- Candidate: d862f46732e6d24a658b79d6655febbcad6a72b7
- Effort: medium
- Lenses: plan
- Lines: 20
- Digest: ba2f4a96943a13d6

1. **P1.** The hosted repair lacks Calculator’s test dependencies. §5 lines 138, 148 and 150 must require the shared repair workflow to install the dependencies needed by Calculator’s build and prove an actual repair succeeds. Path: A daily run encounters a stale generated README and invokes the Windows build before committing it. Evidence: traced `../SDK/.github/workflows/program-repair.yml:78-115`, `../SDK/tools/build.py:170-174`, `tests/test_window.py:9-10` and `.github/workflows/build.yml:52-59`. The repair omits the package and browser installation that the normal build performs. A failed proof leaves the drift in place.

2. **P1.** The repair targets the wrong artwork directory. §5 lines 138 and 150 must reconcile the SDK family manifest with Calculator’s actual artwork paths and provenance checks, then prove that repairing a stale banner changes the displayed asset. Path: Impossible Brand updates a Calculator banner or social preview. Evidence: traced `../SDK/site/family.json:31-33`, `../SDK/tools/family_sync.py:610`, `README.md:6-8` and `tests/test_public.py:144-156`. The SDK writes `brand/` while Calculator consumes and verifies `identity/`. Updating the consumed files also requires keeping their recorded source commit and hashes consistent.

3. **P1.** A successful workflow can conceal an unsuccessful repair. §5 lines 148, 150 and 154 must bind evidence to the exact dispatched run, candidate, event and repair job, then read back the resulting commit and repaired bytes. Require a second clean run with no changes and a failed-proof case that preserves the original content. Path: A normal push runs only the site job, or a repair encounters a failed build and records an issue. Evidence: traced `.github/workflows/site.yml:16-25`, pinned `../SDK/tools/program_repair.py:117-124` and `../SDK/tools/family_sync.py:749-759`. Both repair tools can report known faults while returning success. The latest workflow result cannot establish that repair ran or succeeded.

4. **P2.** Calculator-specific drift can escape scheduled notification. §5 lines 138 and 151 must require the scheduled check to exercise Calculator’s page-state, key and example checks even when no generated file needs changing, and report failures by name. Path: A guide answer or page status becomes stale while the generated README, copies and SDK pin remain current. Evidence: traced pinned `../SDK/tools/program_repair.py:71-79,111-114` and `../SDK/tools/program_pages.py:439-464`. The full proof runs conditionally, and the unconditional shared check does not run Calculator’s tests.

5. **P2.** The notification contract promises one issue without testing its lifecycle. §5 lines 138, 150 and 154 must specify whether there is one aggregate issue or one per repair category, reconcile that choice with the SDK, and verify creation, deduplication, updates, closure after recovery and preservation when a check cannot obtain an answer. Path: README drift and a refused SDK pin occur together, or GitHub temporarily fails to answer. Evidence: traced pinned `../SDK/tools/program_repair.py:83-100,123` and `../SDK/tools/family_sync.py:586,758`. The shared tools use distinct issue titles for pages, copies and pins.

6. **P2.** The threat model contradicts the shared workflow’s concurrent-push behaviour. §5 line 143 must either require refusal until the next day or explicitly accept bounded retries against refreshed `main`. Test a competing push, preservation of its changes, a changed SDK pin and exhausted retries. Path: A developer pushes while the daily repair is preparing its commit. Evidence: traced pinned `../SDK/tools/program_repair.py:35-58,66-70`. Publication retries up to three times immediately. A moved pin has a separate refusal path.

7. **P2.** The threat model omits interrupted repairs and externally supplied issue content. §5 line 143 must cover failed writes, interrupted publication, unavailable GitHub operations and issue ownership. Require recovery without losing committed work or editing a person’s issue. Path: A hosted runner is interrupted, GitHub refuses an operation, or a public contributor opens an issue matching the automation’s title and introductory text. Evidence: traced pinned `../SDK/tools/program_repair.py:41-59,85-100`. Issue selection checks title and body prefix without verifying the author. The section requires no recovery or ownership proof.

8. **P2.** The broken-link checkpoint accepts unrelated failures. §5 lines 147 and 154 must establish a clean baseline with the pinned SDK, introduce a specific missing local target, assert the diagnostic names that target, restore it and verify success. Path: An unrelated stale generated block already makes the checker exit 1 before the planted fault. Evidence: traced pinned `../SDK/tools/program_pages.py:439-449,497-518`. Multiple independent failures produce the same exit status. The sibling SDK checkout is also at `c20828f4`, while `sdk.json:3` pins `8a4589b7`.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention

- Planned: gap 1, what the tests need is one list that the shared repair installs in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 2, the rows of the family name identity/ in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 3, the evidence is one named run with the commits before and after and a second run that changes nothing in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 4, the daily run starts the tests of Calculator too in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 5, the guide names the three issues and who closes them in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 6, the guide says that a repair tries again at once in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 7, the behaviour after an interruption and the ownership of issues are tied to the tests of the SDK in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314
- Planned: gap 8, the link is broken on a clean state and named and mended in e4cb6611a765b1e64317bfa4a6af35a1b9ba8314

## Round 1: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T10:54:27Z
- Candidate: 5c8d5e46901ddd417f19f225c61ff5346b053a9f
- Effort: medium
- Lenses: adversarial, integration, source-defect, consistency, quality, optimization
- Lines: 34
- Digest: 8da187f81aff9bf9

## adversarial: needs-attention

1. **P2.** Publication can use a revision that failed Calculator’s checks. `.github/workflows/site.yml:31,60-61` checks out `main` for inspection, then delegates publication without passing the inspected commit. **Path:** A second push lands after `look` succeeds and before the shared workflow checks out the program, once `page.address` is configured. **Evidence:** traced through ImpossibleSDK `program-site.yml:42,79,90-93,106`. The publisher resolves `github.ref_name` again and can deploy the second revision independently of its own failed `look` job. Reproduce by pushing a revision that breaks a Calculator-specific page assertion during that interval.

## integration: needs-attention

2. **P1.** Automatic banner updates cannot pass their own proof. `tests/test_public.py:269-277` requires each banner and social preview to match the fixed digest in `identity/README.md:9-11`. **Path:** Impossible Brand publishes a replacement banner and the scheduled repair copies it into Calculator. **Evidence:** traced against SDK commit `26d28110`, `tools/family_sync.py:682-686`. The repair replaces only the image and invokes the full proof before committing. The unchanged digest rejects every genuine replacement. Reproduce by changing a banner in Brand and running the copy repair. The repair needs to update the provenance and checksums together with the approved pictures.

## source-defect: needs-attention

3. **P3.** The documented push-race behavior contradicts the accepted threat model. `docs/building.md:40` promises an immediate retry, while the accepted model requires refusal until the next day. The documentation follows the implementation in SDK `tools/program_repair.py:35-56`, which attempts publication up to three times, and the §5 checklist explicitly requests that behavior. Reproduce by comparing those sources with the section’s threat model. The governing contract needs reconciliation.

## consistency: approve

No additional findings.

## quality: needs-attention

4. **P1.** The daily check accepts incorrect arithmetic examples. `tests/test_public.py:194-206` validates example syntax without checking the displayed result. `.github/workflows/site.yml:39,52-57` never runs the engine tests that evaluate those examples. **Path:** A guide editor changes the displayed result of `3 + 4` from `7` to `8` on a day when no automatic repair is necessary. **Evidence:** ran an in-memory substitution through `python3 -B -c` calling `tests.test_public.FIXTURE.examples` on `docs/guide/standard.md`. It returned `(['3', '+', '4', '='], '8')` without rejecting it. The actual arithmetic comparison lives in `tests/engine_tests.c:317`, outside the daily inspection. The separate push build does not gate this publication workflow.

5. **P2.** The page-state check treats planned and in-progress pages as interchangeable. `tests/test_public.py:84-91` distinguishes only completed from incomplete, despite the three states defined in `README.md:57`. **Path:** A README editor marks Scientific as planned even though its window already opens. **Evidence:** ran `python3 -B -c 'import tests.test_public as t; print(t.wrong_pages(t.read("README.md").replace("| Scientific | 🚧","| Scientific | 📋"), t.read("todo/01-calculator/TODO-02-windows-11-design.md")))'`. It returned `[]`. The test also accepts arbitrary non-completion symbols on unfinished rows.

## optimization: approve

No measured target violation identified.

LENS adversarial: findings
LENS integration: findings
LENS source-defect: findings
LENS consistency: clean
LENS quality: findings
LENS optimization: clean
HIGHEST: P1
OVERALL: needs-attention
