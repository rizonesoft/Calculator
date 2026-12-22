# Calculator

A program for Windows and, later, Impossible OS, built on Impossible SDK. Status: started, no release yet.

## Build

Install Pillow for Python 3 to prepare the window icon and compare native frames. Clone Impossible SDK beside this folder at the commit in `sdk.json`, then run this in Windows or WSL:

```
python ../SDK/tools/app_build.py .
```

`engine/` has no window and calls no Windows function. `src/` is the program around it.

## Speed

A hover shows in about 2 ms and a digit in about 3 ms at 150 percent. [docs/performance.md](docs/performance.md) has the measurements and the limits every build is held to.

## Design

[design/SPEC.md](design/SPEC.md) is the contract and `design/calculator.html` the working design. `python3 design/check_design.py` compares the page with its frames; it needs Playwright with Chromium, Pillow and NumPy.

The interactive window runs Standard. The new first row has replaced the painted header. Switching a live window to other page sizes awaits SDK D07 T01 §25. The Windows title bar and page bodies are tracked in `todo/01-calculator/TODO-02-windows-11-design.md`.

### Checking native captures

From WSL run `IMPOSSIBLE_BUILD="$PWD/build/linux" python3 -m unittest discover -s tests -p test_window.py` to compare the first rows in both themes. The full-page command `python3 tools/check_native.py standard` will report differences until the page body and title bar are complete. The checker uses `IMPOSSIBLE_BUILD` (default `build/linux`) or `--program PATH` and needs Python 3.12+, NumPy and Pillow. For Windows programs, install 64-bit Windows Python on PATH as `python.exe` or set `WINDOWS_PYTHON` to its executable path in WSL. A Windows job closes the entire capture tree on timeout or interruption. The checker prints the fresh scratch folder for each run. Use `--below-title` or `--within "Standard"` only during development.

Each invocation gets `--design-state <slug> --theme <dark|light> --out <empty folder>` and writes a complete opaque `<slug>-<theme>.png` plus UTF-8 `layout.json` keyed by slug. Follow `design/layout.json`, reporting the current theme's ink and fill as strings in the same element order. The checker joins the two colours and requires identical geometry. The checker launches `Calculator-capture.exe` by default. It draws the live first row and reports its elements for Standard, Scientific, Programmer, both Date views, Converter and Settings. Keep on top has no first row. The release program refuses capture options. `python3 -m unittest tests.test_check_native` exercises the checker with a stand-in.

## License

GPL-3.0-only. See [LICENSE](LICENSE).

[Selenium UI 1.103](assets/fonts/OFL.txt) (Impossible Fonts v2.013, `93c45a00`) and [Argon Regular](assets/fonts/Argon-OFL.txt) from Impossible Fonts are distributed under the SIL Open Font License 1.1. Fixed Regular labels use the approved preview’s [Selenium UI 1.101](assets/fonts/OFL.txt) from Impossible Fonts `da56638`. The SDK uses Argon for characters missing from the selected face, including √, π, ˣ and ʸ in those labels. Changing readouts retain Selenium UI 1.103 with tabular digits. The SDK draws a hexadecimal code point box when neither face covers a character.
