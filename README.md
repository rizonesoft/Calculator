# Calculator

A program for Windows and, later, Impossible OS, built on Impossible SDK. Status: started, no release yet.

## Build

Install Pillow for Python 3 to prepare the window icon and compare native frames. Clone Impossible SDK beside this folder at the commit in `sdk.json`, then run this in Windows or WSL:

```
python ../SDK/tools/app_build.py .
```

`engine/` has no window and calls no Windows function. `src/` is the program around it.

## Design

[design/SPEC.md](design/SPEC.md) is the contract and `design/calculator.html` the working design. `python3 design/check_design.py` compares the page with its frames; it needs Playwright with Chromium, Pillow and NumPy.

The window that is built today is the Standard page of the design before this one. `todo/01-calculator/TODO-02-windows-11-design.md` replaces it.

## License

GPL-3.0-only. See [LICENSE](LICENSE).

The unmodified Lato and Liberation Sans fonts in `assets/fonts/` are distributed under the [SIL Open Font License 1.1](assets/fonts/OFL.txt).
