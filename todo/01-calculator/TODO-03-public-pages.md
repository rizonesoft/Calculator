---
schema_version: 1
id: public-pages
domain: 01-calculator
status: done
title: "TODO-03 -- Public Pages"
---

# TODO-03 -- Public Pages

> **Goal:** A person who finds Calculator on GitHub or at `calculator.impossibleos.co` sees what it is, what works today and how to build it, in the look of the Impossible family, and nothing they read has gone stale.

> **Current state:** Measured 2026-12-22 at `04eb04f`. `README.md` is plain text for builders without a banner, badge or picture. No user documentation exists. The repository is public, its About box has a description and no website or topics. GitHub Pages is on, built by a workflow, and the Watcher set the address and DNS of `calculator.impossibleos.co`; nothing is published there. The SDK's kit for program sites does not exist yet.

## Inputs

- The operator's request of 2026-12-22 20:53: "give their repos the premium treatment like SDK, Fonts, Brand, and OS", with websites, links and "drift detection and automatic repair". The Watcher's brief is `../OS/.claude/overnight/watcher/operator-request-2026-12-22-program-pages.md`.
- `../SDK/README.md`: the family's style. `identity/`: the program's icon from Impossible Icons, its banners from Impossible Brand.
- `Calculator-capture.exe` from `src/capture.c`: draws every state of the real program.
- -> XREF: D01 T02 §27 -- the release, which refreshes these pages with the finished program

## Outcome

- The README, the documentation and the website say only what the program of that commit does, and say that no release exists while none does.
- Every picture is made by the program itself, in both themes.
- What drifts is found by a check and repaired by a scheduled workflow; what a machine cannot repair fails by name.

**Adjacency:** list=not-applicable (pages hold no records); document=applicable @ D01 T03 §3; settings=not-applicable (the pages have no settings); reporting=not-applicable (nothing is counted); notifications=applicable @ D01 T03 §5; permissions=not-applicable (everything here is public); audit=not-applicable (git holds the history); exchange=not-applicable (nothing is imported); reverse=not-applicable (a revert restores a page)

**Adjacency rationale:** The documentation is what a person reads and keeps. The repair workflow is the only thing that has news to tell.

## Implementation Order

| Order | Section | Deliverable | Depends On | Status |
| ----- | ------- | ----------- | ---------- | ------ |
| 1 | §1 | Family README and banner | T02 §11 | [x] |
| 2 | §2 | Screenshots of the real program | T02 §31 | [x] |
| 3 | §3 | User documentation | §1 | [x] |
| 4 | §4 | Repository facts and links | §1 | [x] |
| 5 | §5 | Drift check and automatic repair | §2, §3, §4 | [x] |
| 6 | §6 | Website | §2, §3, §4 | [x] |

## 1. Family README and banner

> **Started:** 2026-12-23T05:08Z

The first thing a person sees. The prose is the program's own; the layout follows `../SDK/README.md`.

**Corrected 2026-12-23:** Impossible Brand has drawn the banners and a social preview (its commit 56f92653eeea5dfea6bc304ca1e73db1418d3d8c, `identity/programs/calculator/`), so the README does not wait with `identity/icon-256.png`. The social preview of a GitHub repository can only be uploaded by its owner in the settings, so its file is kept in `identity/` and the upload is an owner item in the run file, open until the owner has done it and the preview address of the repository serves the picture. The test is new in this section. The SDK now writes the head, status, highlights, pictures, build and licence of a README from `page` in `app.json` (`tools/program_pages.py`, since 8a4589b7) and takes the banners from `identity/`, as Sudoku has them. The banners move there, the rows of `site/family.json` in the SDK move with them, and the words between the parts stay this program's own.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** GitHub shows the page in light and dark, on a phone and on a desktop, and the files may be checked out on Windows or Linux with either line ending. A file that is renamed or a page that starts to work later makes the text wrong, so the test reads the files behind it. The text is written by hand in this project; the pictures come from one named commit of a repository of the family, are compared with it byte for byte and are never run. No program reads these pages, and one writer changes them.

**Build order:**

1. Put the pictures in `identity/` and their origin in `identity/README.md`. Done when: the commit, the paths in Impossible Brand and three SHA-256 sums are there.
2. Write `README.md` and `docs/building.md`. Done when: every claim in them has a test or a file behind it.
3. Hold both in `tests/test_public.py`. Done when: each planted mistake is refused.

- [x] Copy the light and dark banner and the social preview from Impossible Brand into `identity/`. Done when: `identity/README.md` names Brand's commit, the path and the SHA-256 of each; `tests/test_public.py` compares each with its sum in every checkout and with Brand's commit where that can be read; and a changed picture fails with and without Brand's folder. Cheaper substitute: a picture made here.
- [x] Open `README.md` with the banner by theme, the name and one sentence. Done when: `program_pages.py readme --check` of the SDK fails if a theme or the fallback names the wrong file, the alternative text says what the program does, and pictures of the pushed page on GitHub in a headless browser, in light and dark at 390 and 1280 pixels wide, show the right banner whole and nothing wider than the page. The findings file records the four. Cheaper substitute: one picture for both.
- [x] Add badges for the build, licence, Windows x64 and Impossible OS to `README.md` through the SDK's part. Done when: each links to its proof, and the test fails unless the build badge follows a workflow of this repository that runs on `main` and builds the program. Cheaper substitute: a badge with typed text.
- [x] Link the family in `README.md`: Impossible OS, SDK, Fonts and Brand. Done when: `https://impossibleos.co/`, `https://sdk.impossibleos.co/`, `https://fonts.impossibleos.co/` and `https://brand.impossibleos.co/` are linked and every web address of the page answers 200 on the day of the commit, as recorded in the findings file. Cheaper substitute: names without links.
- [x] Say what works today, what is in progress and that there is no release in `README.md`. Done when: the test takes each page's state from its section in the plan, so a page said to work before its section is verified fails, and so does one still called unfinished after it; a page of the program without a row fails, and so does a README that stops saying that there is no release; a page that only shows a number is called unfinished in words; what Standard does is named with the code or test behind each claim in the findings file. Cheaper substitute: the list of the design.
- [x] Move the notes for builders about the design, captures and fonts from `README.md` to `docs/building.md`. Done when: the README names what has to be installed and the SDK folder beside this one, links `docs/building.md` and builds with one command; the test fails without any of these or if the command names no program of the pinned SDK; the command built a fresh clone, as recorded in the findings file; and each paragraph that leaves it is in `docs/building.md` or named with its reason in the findings file. Cheaper substitute: deleting them.
- [x] Hold the pages in `tests/test_public.py`. Done when: a link of `README.md`, `docs/building.md` or `docs/performance.md` to a file that is not there, to one outside the project, or in other capitals than the file that Git keeps fails by name on Windows and Linux, and text with CRLF line ends gives the same answers. Cheaper substitute: reading the page.
- [x] Commit: `docs: README in the style of the family`

**Test checkpoint:** `python3 -m unittest tests.test_public` exits 0, and fails when a link of `README.md` points to a file that is not there.

> **Verified:** 2026-12-23 | §1 | bf6275cb02869900ceda7b852475532f784ae64e
> **Review:** `docs/reviews/d01-t03-s1.json`

## 2. Screenshots of the real program

> **Started:** 2026-12-23T10:11Z

Pictures of the program, never of the design's frames. The SDK's `tools/program_pages.py screenshots` takes them from `Calculator-capture.exe` and refuses one that is old, empty, cut or the same in both themes.

**Phase:** 2
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 through the pinned SDK, from Windows or WSL; the capture program is the only writer and writes into a temporary folder on a private desktop, from where the SDK's tool puts whole files into `docs/screenshots/`; a picture that is old, empty, cut, the same in both themes or changed by hand is refused by name; no person's data is in a picture, because the sum is fixed.

**Build order:**

1. Name the pictures in `app.json`. Done when: the SDK takes each.
2. Show them in `README.md`. Done when: each has alternative text.

- [x] Name the working page with its alternative text under `page.screenshots` in `app.json`, and take it at 200 percent in both themes. Done when: `docs/screenshots/` holds both, made by the SDK that `sdk.json` names from the program of this commit, which the findings file records; the check of that SDK names the picture after a pixel of it is changed, after one theme is put in the place of the other, and after a run that stopped between the two; and the next run mends each. An empty, cut or equal picture is refused by the SDK's own test, whose name and result the findings file has. Cheaper substitute: `design/frames/`.
- [x] Show Standard in light and dark in `README.md`. Done when: the picture follows the reader's theme, has its alternative text and is not wider than the page on GitHub at 390 pixels; and `program_pages.py readme . --check` fails after the block is taken out, the themes change places, the fallback is broken or the alternative text is emptied. Cheaper substitute: one theme.
- [x] Commit: `docs: pictures of the real program`

**Test checkpoint:** `bosun run -- python3 ../SDK/tools/app_build.py .` ends with the pinned SDK's check of the README and the pictures and exits 0, and that check fails when one pixel of a picture is changed.

> **Verified:** 2026-12-24 | §2 | 638de2b48335a590b4ad2b1ad56d168fae348308
> **Review:** `docs/reviews/d01-t03-s2.json`

## 3. User documentation

> **Started:** 2026-12-23T10:11Z

What a person needs to use Calculator, for the pages that work. A page of the program that is finished later adds its own part in its own section.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** text for people on any platform, in checkouts with either line ending; no program writes these pages and one writer changes them; the test reads them and `src/`, runs no text of theirs as a command, and refuses a link out of the project; a key or an answer that changes in the program makes the page wrong, so both are compared.

**Build order:**

1. Write the pages in `docs/guide/`. Done when: `README.md` names every one.
2. Tie the key table to the program. Done when: a changed key fails the test.

- [x] Write what it does and how to sum, repeat, keep and copy in `docs/guide/standard.md`. Done when: `tests/guide_fixture.py` gives every example to `tests/engine_tests.c`, which presses it; an example outside the tables, a row that cannot be pressed and a wrong answer each fail; and the page says what to do after an error, a refused paste and a copy that failed, each with the test behind it in the findings file. Cheaper substitute: examples nobody ran.
- [x] Write every key of the working pages in `docs/guide/keys.md`. Done when: the engine's test tries every key with every modifier, and each that presses a button is in the table with the right button and no other; a key that `src/standard.c` begins to use for the window fails until the page names it. Cheaper substitute: a list from memory.
- [x] Write settings and where files are in `docs/guide/files.md`. Done when: it names what the program writes today, how to remove it, and what is not there yet; and the test fails when a source of the program begins to write a file or a setting while the page says that it writes none. Cheaper substitute: the plan.
- [x] Write what works with keyboard, contrast, text size and screen reader in `docs/guide/accessibility.md`. Done when: each gap names the section of `todo/` that closes it, the test fails when that section is done or has another name, and the findings file has the test behind each thing that works. Cheaper substitute: a promise.
- [x] Link the four from `README.md`. Done when: the test fails when one of the four is missing, cannot be read or has no link, when a fifth has none, and when a link of any kind leads out of the project. The website takes them in §6. Cheaper substitute: a folder.
- [x] Commit: `docs: guide for the people who use it`

**Test checkpoint:** `tools/sanitize.sh ../SDK` and `python3 -m unittest tests.test_public` exit 0, and the first fails when a key in `docs/guide/keys.md` or an answer in `docs/guide/standard.md` is changed.

> **Verified:** 2026-12-23 | §3 | f42edd97d3c3af644440fab917a02cb2c6da8c36
> **Review:** `docs/reviews/d01-t03-s3.json`

## 4. Repository facts and links

> **Started:** 2026-12-23T10:11Z

What GitHub shows beside the code, from the same facts as the README.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** GitHub is asked over HTTPS with the operator's own signed-in `gh`, whose token is never printed; one writer sets the facts and they are read back; an address or a topic that GitHub refuses leaves the old ones, and the live check names each difference; the text comes from this repository only.

**Build order:**

1. Write the facts under `page` in `app.json`. Done when: every place reads them from there.
2. Set GitHub from them. Done when: reading back gives the same.

- [x] Write the one line, topics, repository and highlights under `page` in `app.json`, and leave `address` empty until §6 has a website to name. Done when: `app_build.py` accepts it, each highlight is a claim that the findings file of §1 ties to its code or test, and no version, count or commit is typed. Cheaper substitute: text in each place.
- [x] Set the About box and topics of `rizonesoft/Calculator` from them with `tools/about.py`, which asks GitHub through `gh api` and can put back what it changed. Done when: the repository in `app.json`, the remote `origin` and the one that GitHub answers for are all `rizonesoft/Calculator` before anything is written; the old values stand in the findings file and are what is put back if a write is refused, stopped or loses its answer; and `program_pages.py check . --live --no-pictures` of the pinned SDK finds all the same. Cheaper substitute: typing other words in the browser.
- [x] Try the check against other values without touching GitHub. Done when: with the answer of GitHub replaced, a wrong description, homepage and topic are each named, no answer is told apart from a wrong one, and matching values pass. Cheaper substitute: a word changed in `app.json`, which makes the README stale as well.
- [x] Say in `docs/building.md` how GitHub follows `app.json`, also after a commit is taken back. Done when: the commands there set the line, the homepage and exactly the listed topics again, and running them on facts that are in step changes nothing. Cheaper substitute: a git revert, which leaves GitHub as it was.
- [x] Commit: `docs: one source for what GitHub says`

**Test checkpoint:** `python3 ../SDK/tools/program_pages.py check . --live --no-pictures` exits 0, and names the About box after GitHub's answer is replaced by another line.

> **Verified:** 2026-12-23 | §4 | 2f128bf703af1fff5e6a3745f0bcb89074ab3922
> **Review:** `docs/reviews/d01-t03-s4.json`

## 5. Drift check and automatic repair

> **Started:** 2026-12-23T19:18Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T11:17Z; its review chain is kept as `docs/reviews/01-calculator/D01-T03-s5-chain2.md`. What changed: the threat model says now that a repair starts again at once from the new `main` when somebody pushed in between, three times at most, and leaves it to the next day only when that push changed `sdk.json`, and what a run leaves that is stopped before or after its push. That is what the SDK does. Nothing is built anew.

**Corrected 2026-12-23 (plan review):** the findings of `docs/reviews/01-calculator/D01-T03-s5.md` are taken. The parts of the README, the copies of one owner and the pin are three repairs, each with its own proof, commit and issue, and what one of them has pushed stays when a later one fails. Where a push in between changed `sdk.json`, the parts of the README wait for the next day, because the SDK it named words them, and a copy is proved again with the SDK that `main` then names: more exact than "leaves all" in the threat model below. The place of the banners with their sums and the needs of the tests on Windows are mended in the SDK and come with the next pin, so the hosted run waits for it.

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T10:11Z; its review chain is kept as `docs/reviews/01-calculator/D01-T03-s5-chain1.md`.

Request 1798058510360826-37191b of impossible/apps (taken, open): one real run of this repair as the proof for all programs. Change one word inside a generated part of `README.md`, put one dead link into its prose, and start `site.yml` by hand, once the Build of SDK main is green. Expected: the part comes back, one issue opens for the link, and the website is published. Then take the link out, which closes the issue, and answer with the number of the run.

The operator asked for "drift detection and automatic repair". The SDK owns the tools: `app_build.py` ends with the check of the pages, and `program-repair.yml` puts the generated parts, copies and the pin right once a day and keeps one issue for what a person has to do.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** GitHub-hosted runners; the shared workflows are those of Impossible SDK, a repository of the same owner; only the repair job may write contents and issues, and only the site job may publish; a pull request starts neither; a push during a repair is never overwritten, because the repair starts again from the new `main`, three times at most, and leaves the rest to the next day, and it leaves all to the next day when that push changed `sdk.json`; a run that is stopped before its push leaves `main` as it was, one that is stopped after it leaves a commit that passed every test, and in both cases the next run looks at everything anew and brings the issues up to date; an issue counts as the repair's own by its title and first words, so a stranger who copies both has it edited or closed, which harms nothing; no secret is named.

**Build order:**

1. Find drift in the build. Done when: a planted fault stops it by name.
2. Repair it on a schedule. Done when: the hosted run is green.

- [x] Call the SDK's repair once a day from `.github/workflows/site.yml`, with what the tests need in `tools/ci-requirements.txt` and the banners of `site/family.json` in `identity/`. Done when: a run started by hand on a commit whose README has an old part shows its Windows job `pin` done, the needs of the tests installed before the first proof, and a commit of the repair whose difference is exactly that part; the number of the run, the commit before and after, that difference and the log of the job are in the findings file; a second run, started on the commit that came out, changes nothing; a repair whose proof fails adds no commit of its own and says so in its issue; the log shows the copies and the pin looked at without an error, with an SDK whose `family_sync.py repair` a test runs as a command, whose `site/family.json` sends the banners to `identity/`, and whose test takes a new banner together with its line and commit in `identity/README.md`; and `tests/test_public.py` holds the daily time, the start by hand, that a push starts no repair, that a pull request starts nothing, and which job may write what. Cheaper substitute: running it here.
- [x] Say in `docs/building.md` what the repair does alone and what it asks a person. Done when: it names the three issues that the SDK keeps (the pages, the copies, the pin), who closes them, that a repair tries again at once when somebody pushed in between, but the parts of the README wait where that push changed `sdk.json`, that the next day's run takes up what was cut off, and that a guide or a state that has become wrong makes the day's run red with the name of the test and opens no issue by itself, while on a day when something is repaired too the proof fails on it and the issue of that repair names it; and it says that a red run is seen on the page of the workflow, and that GitHub tells whom its settings name, which is no promise of ours; and each is tied in the findings file to the SDK's test of it. Cheaper substitute: a link to the workflow.
- [x] Hold what the shared check cannot know in `tests/test_public.py`: the state of each page against its section in the plan, the key table and the examples of the guide. Done when: a planted fault of each fails by name, nothing in it repeats the SDK's check, and the daily run starts these tests also on a day when nothing needs repair. Cheaper substitute: a list to read.
- [x] Commit: `docs: drift is found and repaired`

**Test checkpoint:** `gh run view <the run of the findings file> --json conclusion,event,headSha,jobs` shows the job `pin` done with a success, `git show` of the commit it made shows exactly the old part mended, the second run of the findings file stands on that commit and made none, and `python3 ../SDK/tools/program_pages.py check . --no-pictures` exits 0, exits 1 and names exactly the missing file after one link of `README.md` is broken, and exits 0 again after it is mended.

> **Verified:** 2026-12-25 | §5 | bae5cbbfaeb1ba9571e430c72f393aaf8e2e967a
> **Review:** `docs/reviews/d01-t03-s5.json`

## 6. Website

> **Started:** 2026-12-23T10:11Z

A home page and the documentation at `calculator.impossibleos.co`, made by the SDK's kit for programs. On 2026-12-23 the name already led to GitHub Pages and answered 404.

**Phase:** 2
**Needs:** none
**Surface:** yes
**Fidelity:** the SDK's `tools/program_site.py` at the pinned commit, which the operator approved for every program; `design/SPEC.md` "Acceptance" for the pictures.
**Job:** learn what Calculator is, see it, and get to the guide or the code.
**Treatment:** the kit's template and family header; colour from `identity/icon-256.png`.
**Chrome:** none; it is a web page.
**Threat model:** a public website of files without script input, form, cookie or tracker, published only from `main` by GitHub Pages over HTTPS; the files come from this repository and the SDK; an interrupted publish keeps the old site; an old copy at the edge is told apart by the live check, which asks for each file anew.

**Build order:**

1. Name the address and build it with the kit. Done when: it passes the kit's checks.
2. Publish it. Done when: the live copy equals the built one.
3. Name it on GitHub. Done when: the About box answers with it.

- [x] Build the home page and `docs/guide/` with `program_pages.py site`. Done when: the kit's audit of every page passes in the hosted run, and pictures of the home page and one guide in light and dark at 390 and 1280 pixels show nothing cut or wider than the page. Cheaper substitute: a page of its own.
- [x] Hold what is Calculator's own on the site in `tests/site_check.py`, which the hosted run starts on the built site. Done when: the four guides are there and reached from the home page, the index and each other, and one left out fails by name; the searches "percent", "screen reader" and "copy" find the page that the test names, and nonsense finds nothing; Copy gives the whole build command; and the home page leads to the table in the README that says what works. How search, theme and copy behave when a browser refuses storage, the clipboard or the index is the SDK's, and the findings file names its tests. Cheaper substitute: the kit's audit alone.
- [x] Publish it from `.github/workflows/site.yml`. Done when: the exact address `https://calculator.impossibleos.co/` is in `app.json` and the test fails without it; the deploy job of the named run is green; HTTPS answers with the built bytes and an unknown address gives the 404 page; and a run that is stopped before its deploy leaves the live pages as they were, with the next one publishing the new bytes. Cheaper substitute: the address on github.io.
- [x] Link the website from `README.md` and the About box through `page.address`. Done when: both answer. Cheaper substitute: the README alone.
- [x] Commit: `site: calculator.impossibleos.co`

**Test checkpoint:** `python3 ../SDK/tools/program_pages.py check . --live --no-pictures` exits 0, and names the page when one published byte differs.

> **Verified:** 2026-12-25 | §6 | d60a1479214ae3405b56c035a44f3da19a494b5c
> **Review:** `docs/reviews/d01-t03-s6.json`

## Verification

- `python3 -m unittest tests.test_public` and `python3 ../SDK/tools/program_pages.py check . --live` pass.
- `https://calculator.impossibleos.co/` serves what `main` holds.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.
