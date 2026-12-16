# Calculator

A program for Windows and, later, Impossible OS, built on Impossible SDK. Status: started, no release yet.

## Build

Install Pillow for Python 3 to prepare the window icon and compare native frames. Clone Impossible SDK beside this folder at the commit in `sdk.json`, then run this in Windows or WSL:

```
python ../SDK/tools/app_build.py .
```

`engine/` has no window and calls no Windows function. `src/` is the program around it.

## Standard window

The native Standard window uses SDK tier 2 for clipboard access. The engine remains at tier 0. The mode picker and history pane await their own sections.

After building, run `python3 tools/check_frames.py --suite standard --actual build/native-frames` on a 96 DPI Windows desktop. It runs native interaction tests, opens an ordinary window, then captures both themes with the explicit `--capture-standard` fixture. Each invocation writes a fresh directory. A different desktop scale fails acceptance even when the separate 96 DPI diagnostic is available. Pixel parity remains open.

## License

GPL-3.0-only. See [LICENSE](LICENSE).

The unmodified Lato and Liberation Sans fonts in `assets/fonts/` are distributed under the [SIL Open Font License 1.1](assets/fonts/OFL.txt).
