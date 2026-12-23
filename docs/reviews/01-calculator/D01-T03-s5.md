# D01 T03 §5: Drift check and automatic repair

## Plan self-check:

1. Yes. A broken link stops the build with its name, and the hosted repair of an old part of the page is shown by a commit of its own.
2. A push during a repair is never overwritten: the repair starts again from the new `main`, three times at most, and an issue of its own for the pages, the copies and the pin says what a person has to do.
3. None known. The tests here hold only what the SDK cannot know.
4. `program-repair.yml` and `program-site.yml` exist in the SDK and Sudoku calls both.
5. `.github/workflows/site.yml` and `tests/test_public.py` exist in this build.
6. No stored data and no setting.
7. A page without marks, a part that is there twice and a missing file are refused by the SDK's tests.
8. The repair pushes only onto the commit it read. A push in between makes it start again from the new one, and what another run wrote is judged anew.
9. It runs on GitHub's machines alone. The website is that of the commit that passed, and once `main` is another one its own run publishes.
10. The workflows name no secret, and each job has only the rights it needs.
11. Yes, each item has its action, path, `Done when:` and substitute.
12. A failed repair is tried again the next day, or by hand.
13. Yes: runners, rights, pull requests and two writers.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-23T11:21:17Z
- Candidate: 6cc186696c74888aa94e66fb31755d8678f0f3f0
- Effort: medium
- Lenses: plan
- Lines: 16
- Digest: 94d7b87ea843fa73

1. **P1.** The shared repair workflow currently fails before reporting copy and pin problems. Section lines 150, 162 and 163 must require a corrected SDK workflow and verify both repair paths through their actual command entry points. Path: Every scheduled Calculator repair invokes `family_sync.py repair` for copies and pins. Evidence: ran `python3 -B -c 'import sys; sys.path.insert(0,"../SDK/tools"); import family_sync as f; f.repair=lambda *a:([],[],[]); sys.argv=["family_sync.py","repair",".","--repository","rizonesoft/Calculator"]; f.main()'` with writes stubbed out. It raised `UnboundLocalError` at `family_sync.py:765`. SDK `origin/main` at `d6dd88a2` has the same defect at lines 758, 765 and 769. The workflow calls this version at `program-repair.yml:120,125`.

2. **P1.** The interruption guarantee contradicts the repair's persistence order. Section lines 155 and 163 must specify recovery after a successful push followed by cancellation or an unanswered GitHub request, including reconciliation of outstanding issues on the next run. Path: A hosted run stops between publishing a repair and updating its issue, or GitHub accepts a write but loses the response. Evidence: traced pinned SDK `tools/program_repair.py:53-55,111-123`. The push completes before the online check and issue update. The separate repair stages at `program-repair.yml:115-125` also commit independently. The promised unchanged `main` and issues cannot be guaranteed.

3. **P2.** Calculator-specific drift can escape the repair notification entirely. Section lines 162-164 must require a named issue for an incorrect page state, key or example when generated content needs no repair, and verify its update and eventual closure. Path: A developer changes calculator behaviour without updating the guide. Evidence: traced `.github/workflows/site.yml:23-44` and pinned SDK `tools/program_repair.py:71-79,113-123`. With no generated change, the proof is skipped. Calculator's tests run afterward in the read-only `look` job, after the repair has already decided whether to close the pages issue.

4. **P2.** The hosted evidence does not prove the daily trigger or the permission boundaries. Section lines 155, 160, 162 and 167 must verify the effective schedule, event conditions and job permissions, including refusal of pull-request execution. Path: A workflow edit removes the cron trigger or changes an event condition while manual dispatch continues working. Evidence: traced `.github/workflows/site.yml:3-22` and `todo/01-calculator/TODO-03-public-pages.md:162-167`. The required manual run and its JSON receipt can both pass with the schedule removed. No required assertion checks the trigger or permissions.

5. **P2.** The broken-link checkpoint accepts a warning-only check. Section line 167 must require a nonzero exit for the broken link, identify the exact missing target, and require success after restoration. Path: A contributor breaks a README link and the checker prints the fault while returning success. Evidence: traced `todo/01-calculator/TODO-03-public-pages.md:159,167` and pinned SDK `tools/program_pages.py:494-502,517-518`. The checkpoint asserts exit status only before and after the fault. The separate build test permits a different planted fault.

6. **P2.** The retry contract omits the changed-pin refusal. Section lines 155 and 163 must document and test the case where a concurrent push changes `sdk.json`, requiring safe deferral and recovery with the new SDK. Path: A maintainer updates the SDK pin while a generated README repair is proving its change. Evidence: traced pinned SDK `tools/program_repair.py:40-43,67-70`. The second attempt explicitly refuses a changed pin and defers to the next run. The plan instead promises an immediate retry from the new `main` without naming this exception.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1, the command itself is run by a test of the SDK and the log of the hosted run shows copies and pin looked at in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
- Planned: gap 2, a stop before and after the push are told apart and the next run looks at everything anew in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
- Planned: gap 3, wrong words of a guide or a state make the day's run red by name and open no issue on purpose in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
- Planned: gap 4, a test holds the time, the starts and the rights of each job in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
- Planned: gap 5, the check has to exit with 1 and name the missing file in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
- Planned: gap 6, a push that changed the commit of the SDK leaves the repair to the next day in 072fb8e491a4dd2a785c2bbfaac942b6001b7c90
