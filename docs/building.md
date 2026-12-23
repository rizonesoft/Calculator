# Building Calculator

The [README](../README.md) has the one command that builds and tests. This page has the rest.

## What you need

Windows or WSL on 64-bit x86, Python 3.12 or newer, and Pillow and NumPy to prepare the window icon and compare pictures. Clone [Impossible SDK](https://github.com/rizonesoft/ImpossibleSDK) into a folder named `SDK` beside this one. `sdk.json` names the commit that Calculator is built with, and the build uses that one whatever the folder has checked out.

`engine/` has no window and calls no Windows function. `src/` is the program around it.

## Where is it proved?

Every push is built and tested on GitHub by `.github/workflows/build.yml`: `app_build.py` with every test on Windows, and the engine's tests on Linux through `tools/sanitize.sh`, which finds a read or write outside its memory. To prove a change before it is on `main`, push it to a branch `waiting/<name>` and delete the branch afterwards. `native-input.yml` starts Windows' own Move and Size, which take the real pointer, and runs only there.

Four tests are skipped on GitHub, each for a reason:

- `test_a_program_that_never_started_is_started_again` runs in WSL, because only WSL starts Windows programs that way.
- `test_the_windows_temp_folder_is_asked_for_again` runs in WSL, because only WSL asks for that folder.
- `test_it_refuses_here` runs on a computer of your own, because it proves that such a computer is refused.
- `test_native_dpi_change` needs two screens of different scale. `native-input.yml` changes the scale of a screen that it makes itself instead.

`../SDK/tools/prove.py` stays on a computer of your own before every stamp that asks for it: it lets WSL and Windows run the tests on the same programs. So do the times on a real screen, and the test of the part you change:

```
IMPOSSIBLE_BUILD=build/linux python3 -m unittest tests.test_public
```

## The public pages

`app.json` has the facts once: the line, the topics, the address, the highlights and the pictures. The SDK writes them into the README and the website, and `tests/test_public.py` holds what the words between say to the files behind them.

GitHub's own page follows by hand, because no workflow may change it. Run this after a change of the line, the topics or the address, and also after a commit that takes such a change back:

```
python3 tools/about.py
```

It asks first that `app.json`, `origin` and GitHub mean the same repository, sets the line, the address and exactly the listed topics, reads them back, and puts the old ones back if GitHub refuses a part or something ends it halfway. A computer that goes off cannot do that: the line `before` on the screen has the old values, and the same command sets every part.

Once a day `.github/workflows/site.yml` calls the SDK's repair. It writes old parts of the README again, takes newer copies of the banners and icons, and takes the newest SDK whose build is green, each only if every test of Calculator passes with it. These are three repairs, each with its own commit, and one that has passed stays when a later one fails. If somebody pushed in between, a repair tries again at once on the new `main`; if that push changed the SDK's commit, the parts of the README have to pass with the new SDK or wait for the next day. What was cut off is done the next day too. What it cannot put right stands in an issue of its own for each kind (the pages, the copies, the SDK), which it closes itself when the matter is settled. The day's run also starts `tests/test_public.py`, presses the guide's examples in the engine and looks at the website, so a page that has become wrong turns the run red even when there is nothing to repair. The run names the test and opens no issue by itself, because no repair can end it. On a day when something is repaired too, every test runs with that repair, so its issue names the test as well. A red run is seen under Actions; whom GitHub mails about it depends on the settings of the person who last changed the schedule.

## The design

[design/SPEC.md](../design/SPEC.md) is the contract and `design/calculator.html` the working design. `python3 design/check_design.py` compares the page with its frames; it needs Playwright with Chromium, Pillow and NumPy.

The interactive window runs Standard. The other pages are tracked in [the plan](../todo/implementation-plan.md).

## Checking native captures

From WSL run `IMPOSSIBLE_BUILD="$PWD/build/linux" python3 -m unittest discover -s tests -p test_window.py` to compare the first rows in both themes. `python3 tools/check_native.py Standard inactive-window` compares whole windows; a state of a page that is not built yet reports its differences. The checker uses `IMPOSSIBLE_BUILD` (default `build/linux`) or `--program PATH` and needs Python 3.12+, NumPy and Pillow. For Windows programs, install 64-bit Windows Python on PATH as `python.exe` or set `WINDOWS_PYTHON` to its executable path in WSL. A Windows job closes the entire capture tree on timeout or interruption. The checker prints the fresh scratch folder for each run. Use `--below-title` or `--within "Standard"` only during development.

`--scale <percent>` before `--out` writes only the picture, at that scale, into a folder that is there: the SDK's `tools/program_pages.py screenshots` takes the pictures of the README this way.

Each invocation gets `--design-state <slug> --theme <dark|light> --out <new folder>` and writes a complete opaque `<slug>-<theme>.png` plus UTF-8 `layout.json` keyed by slug. Follow `design/layout.json`, reporting the current theme's ink and fill as strings in the same element order. The checker joins the two colours and requires identical geometry. The checker launches `Calculator-capture.exe` by default. It draws the live first row and reports its elements for Standard, Scientific, Programmer, both Date views, Converter and Settings. Keep on top has no first row. The release program refuses capture options. `python3 -m unittest tests.test_check_native` exercises the checker with a stand-in.

## Fonts

The program draws with [Selenium UI 1.103](../assets/fonts/OFL.txt) (Impossible Fonts v2.013, `93c45a00`) and [Argon Regular](../assets/fonts/Argon-OFL.txt), both from Impossible Fonts under the SIL Open Font License 1.1. Fixed Regular labels use the [Selenium UI 1.101](../assets/fonts/OFL.txt) of the approved preview, from Impossible Fonts `da56638`. The SDK uses Argon for characters missing from the selected face, including √, π, ˣ and ʸ in those labels. Changing readouts keep Selenium UI 1.103 with tabular digits. The SDK draws a box with the hexadecimal code point when neither face covers a character.
