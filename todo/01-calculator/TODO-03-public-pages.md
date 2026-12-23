---
schema_version: 1
id: public-pages
domain: 01-calculator
status: active
title: "TODO-03 -- Public Pages"
---

# TODO-03 -- Public Pages

> **Goal:** A person who finds Calculator on GitHub or at `calculator.impossibleos.co` sees what it is, what works today and how to build it, in the look of the Impossible family, and nothing they read has gone stale.

> **Current state:** Measured 2026-12-22 at `04eb04f`. `README.md` is plain text for builders without a banner, badge or picture. No user documentation exists. The repository is public, its About box has a description and no website or topics. GitHub Pages is on, built by a workflow, and the Watcher set the address and DNS of `calculator.impossibleos.co`; nothing is published there. The SDK's kit for program sites does not exist yet.

## Inputs

- The operator's request of 2026-12-22 20:53: "give their repos the premium treatment like SDK, Fonts, Brand, and OS", with websites, links and "drift detection and automatic repair". The Watcher's brief is `../OS/.claude/overnight/watcher/operator-request-2026-12-22-program-pages.md`.
- `../SDK/README.md`: the family's style. `identity/`: the program's icon from Impossible Brand.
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
| 1 | §1 | Family README and banner | T02 §11 | [ ] |
| 2 | §2 | Screenshots of the real program | T02 §29 | [ ] |
| 3 | §3 | User documentation | §1 | [ ] |
| 4 | §4 | Repository facts and links | §1 | [ ] |
| 5 | §5 | Drift check and automatic repair | §2, §3, §4 | [ ] |
| 6 | §6 | Website | §5 | [ ] |

## 1. Family README and banner

> **Started:** 2026-12-23T05:08Z

The first thing a person sees. The prose is the program's own; the layout follows `../SDK/README.md`.

**Corrected 2026-12-23:** Impossible Brand has drawn the banners and a social preview (its commit 56f92653eeea5dfea6bc304ca1e73db1418d3d8c, `identity/programs/calculator/`), so the README does not wait with `identity/icon-256.png`. The social preview of a GitHub repository can only be uploaded by its owner in the settings, so its file is kept in `brand/` and the upload is an owner item in the run file, open until the owner has done it and the preview address of the repository serves the picture. The test is new in this section.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** GitHub shows the page in light and dark, on a phone and on a desktop, and the files may be checked out on Windows or Linux with either line ending. A file that is renamed or a page that starts to work later makes the text wrong, so the test reads the files behind it. The text is written by hand in this project; the pictures come from one named commit of a repository of the family, are compared with it byte for byte and are never run. No program reads these pages, and one writer changes them.

**Build order:**

1. Put the pictures in `brand/` and their origin in `identity/README.md`. Done when: the commit, the paths in Impossible Brand and three SHA-256 sums are there.
2. Write `README.md` and `docs/building.md`. Done when: every claim in them has a test or a file behind it.
3. Hold both in `tests/test_public.py`. Done when: each planted mistake is refused.

- [ ] Copy the light and dark banner and the social preview from Impossible Brand into `brand/`. Done when: `identity/README.md` names Brand's commit, the path and the SHA-256 of each; `tests/test_public.py` compares each with its sum in every checkout and with Brand's commit where that can be read; and a changed picture fails with and without Brand's folder. Cheaper substitute: a picture made here.
- [ ] Open `README.md` with the banner by theme, the name and one sentence. Done when: the test fails if either theme or the fallback names the wrong file, the alternative text says what is in the picture, and pictures of the pushed page on GitHub in a headless browser, in light and dark at 390 and 1280 pixels wide, show the right banner whole and nothing wider than the page. The findings file records the four. Cheaper substitute: one picture for both.
- [ ] Add badges for the build, licence, C, Windows x64 and Impossible OS to `README.md`. Done when: each links to its proof, and the test fails unless the build badge follows a workflow of this repository that runs on `main` and builds the program. Cheaper substitute: a badge with typed text.
- [ ] Link the family in `README.md`: Impossible OS, SDK, Fonts and Brand. Done when: `https://impossibleos.co/`, `https://sdk.impossibleos.co/`, `https://fonts.impossibleos.co/` and `https://brand.impossibleos.co/` are linked and every web address of the page answers 200 on the day of the commit, as recorded in the findings file. Cheaper substitute: names without links.
- [ ] Say what works today, what is in progress and that there is no release in `README.md`. Done when: the test takes each page's state from its section in the plan, so a page said to work before its section is verified fails, and so does one still called unfinished after it; a page of the program without a row fails, and so does a README that stops saying that there is no release; a page that only shows a number is called unfinished in words; what Standard does is named with the code or test behind each claim in the findings file. Cheaper substitute: the list of the design.
- [ ] Move the notes for builders about the design, captures and fonts from `README.md` to `docs/building.md`. Done when: the README names what has to be installed and the SDK folder beside this one, links `docs/building.md` and builds with one command; the test fails without any of these or if the command names no program of the pinned SDK; the command built a fresh clone, as recorded in the findings file; and each paragraph that leaves it is in `docs/building.md` or named with its reason in the findings file. Cheaper substitute: deleting them.
- [ ] Hold the pages in `tests/test_public.py`. Done when: a link of `README.md`, `docs/building.md` or `docs/performance.md` to a file that is not there, to one outside the project, or in other capitals than the file that Git keeps fails by name on Windows and Linux, and text with CRLF line ends gives the same answers. Cheaper substitute: reading the page.
- [ ] Commit: `docs: README in the style of the family`

**Test checkpoint:** `python3 -m unittest tests.test_public` exits 0, and fails when a link of `README.md` points to a file that is not there.

## 2. Screenshots of the real program

Pictures of the program, never of the design's frames.

**Phase:** 2
**Needs:** display-session
**Surface:** no

**Build order:**

1. Make the pictures with `tools/screenshots.py`. Done when: two runs give the same bytes.
2. Show them in `README.md`. Done when: each has alternative text.

- [ ] Draw each working page at 200 percent in both themes with `Calculator-capture.exe` through `tools/screenshots.py`. Done when: `docs/images/` holds them, two runs give the same bytes and a page that does not work yet is refused by name. Cheaper substitute: `design/frames/`.
- [ ] List each picture with its state, theme and alternative text in `docs/images/pictures.json`. Done when: a picture without an entry or an entry without a picture fails. Cheaper substitute: names in the script.
- [ ] Show Standard in light and dark in `README.md`. Done when: the picture follows the reader's theme. Cheaper substitute: one theme.
- [ ] Commit: `docs: pictures of the real program`

**Test checkpoint:** `python3 tools/screenshots.py --check` exits 0 after a build, and fails when one pixel of a picture is changed.

## 3. User documentation

What a person needs to use Calculator, for the pages that work. A page of the program that is finished later adds its own part in its own section.

**Phase:** 2
**Needs:** none
**Surface:** no

**Build order:**

1. Write the pages in `docs/guide/`. Done when: the index names every one.
2. Tie the key table to the program. Done when: a changed key fails the test.

- [ ] Write what it does and how to sum, repeat, keep and copy in `docs/guide/standard.md`. Done when: each example gives the stated answer in `tests/test_public.py` through the engine. Cheaper substitute: examples nobody ran.
- [ ] Write every key of the working pages in `docs/guide/keys.md`. Done when: the test compares the table with `engine/keys.c` and `src/standard.c`. Cheaper substitute: a list from memory.
- [ ] Write settings and where files are in `docs/guide/files.md`. Done when: it names what the program writes today, how to remove it, and what is not there yet. Cheaper substitute: the plan.
- [ ] Write what works with keyboard, contrast, text size and screen reader in `docs/guide/accessibility.md`. Done when: each gap names the section of `todo/` that closes it. Cheaper substitute: a promise.
- [ ] Link them from `docs/guide/README.md` and from `README.md`. Done when: no page is without a way to it. Cheaper substitute: a folder.
- [ ] Commit: `docs: guide for the people who use it`

**Test checkpoint:** `python3 -m unittest tests.test_public` exits 0, and fails when a key in `docs/guide/keys.md` is changed.

## 4. Repository facts and links

What GitHub shows beside the code.

**Phase:** 2
**Needs:** none
**Surface:** no

**Build order:**

1. Write the facts in `app.json`. Done when: every place reads them from there.
2. Set GitHub from them. Done when: reading back gives the same.

- [ ] Add the one-line description, topics, address and highlights to `app.json` as the SDK's `docs/app-json.md` allows, or to `docs/facts.json` until it does. Done when: `app_build.py` accepts it and no version, count or commit is typed. Cheaper substitute: text in each place.
- [ ] Set the About box, topics and website address from them with `tools/repo_facts.py`. Done when: reading them back with `gh api` gives the same, and `--check` changes nothing. Cheaper substitute: typing them in the browser.
- [ ] Commit: `docs: one source for what GitHub says`

**Test checkpoint:** `python3 tools/repo_facts.py --check` exits 0, and exits 1 after a word of the description is changed.

## 5. Drift check and automatic repair

The operator asked for "drift detection and automatic repair". The SDK will own the shared tool; until it ships, this section keeps the own parts true, and §6 moves them to the kit.

**Phase:** 2
**Needs:** none
**Surface:** no

**Build order:**

1. Find drift in the build. Done when: each planted fault fails by name.
2. Repair it on a schedule. Done when: a planted fault is gone after one run.

- [ ] Compare generated README parts, pictures, links and the About box with their sources in `tools/public_check.py`. Done when: a planted fault of each kind fails by name, and a network that is down is reported apart and fails nothing. Cheaper substitute: a list to read.
- [ ] Run it for each push in `.github/workflows/public.yml`. Done when: the hosted run is green on `main` and red on a branch with a dead link. Cheaper substitute: running it here.
- [ ] Repair the generated parts on a schedule in `.github/workflows/public.yml`. Done when: it commits only generated files, never prose or code, and a second run finds nothing. Cheaper substitute: a message.
- [ ] Open one issue for what a machine cannot repair and close it when it is gone, in `tools/public_check.py`. Done when: two runs with the same fault leave one issue. Cheaper substitute: a red run.
- [ ] Commit: `docs: drift is found and repaired`

**Test checkpoint:** `python3 tools/public_check.py` exits 0, and exits 1 for each planted fault in `tests/test_public.py`.

## 6. Website

A home page and the documentation at `calculator.impossibleos.co`, made by the SDK's kit for programs. The Need is met when the SDK's `tools/new_app.py` gives a website to a new program.

**Phase:** 2
**Needs:** site-kit
**Surface:** yes
**Fidelity:** the SDK's program site template at the pinned commit, `design/SPEC.md` "Acceptance" for the colours of the pictures.
**Job:** learn what Calculator is, see it, and get to the guide or the code.
**Treatment:** the kit's template and family header; the hero is this program's own.
**Chrome:** none; it is a web page.

**Build order:**

1. Build it with the kit. Done when: it passes the kit's checks locally.
2. Publish it. Done when: the live copy equals the built one byte for byte.

- [ ] Build the home page and `docs/guide/` with the pinned SDK's kit. Done when: light, dark, phone, keyboard and screen reader checks of the kit pass. Cheaper substitute: a page of its own.
- [ ] Publish it from `.github/workflows/pages.yml` to `calculator.impossibleos.co`. Done when: HTTPS answers with the built bytes and an unknown address gives the 404 page. Cheaper substitute: the address on github.io.
- [ ] Read the family list from its one published copy in the kit's build. Done when: a list that cannot be read keeps the last good copy, and a program without a public repository is not linked. Cheaper substitute: typed links.
- [ ] Move `tools/public_check.py` and `.github/workflows/public.yml` to the kit's check and repair. Done when: each planted fault of §5 still fails and the own copies are gone. Cheaper substitute: two checks.
- [ ] Link the website from `README.md` and the About box. Done when: both answer. Cheaper substitute: the README alone.
- [ ] Commit: `site: calculator.impossibleos.co`

**Test checkpoint:** the kit's live check exits 0 for `https://calculator.impossibleos.co/`, and fails when one published byte differs.

## Verification

- `python3 -m unittest tests.test_public` and `python3 tools/public_check.py` pass.
- `https://calculator.impossibleos.co/` serves what `main` holds.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.
