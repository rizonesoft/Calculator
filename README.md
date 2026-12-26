<!-- page:head -->

<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="identity/banner-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="identity/banner-light.png">
  <img alt="Calculator: A calculator for Windows 11 and Impossible OS: exact sums, one small file, no waiting." src="identity/banner-light.png" width="100%">
</picture>

<br>
<br>

[![Build](https://github.com/rizonesoft/Calculator/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/rizonesoft/Calculator/actions/workflows/build.yml)
[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)
[![Windows x64](https://img.shields.io/badge/Windows-x64-0078D4)](https://github.com/rizonesoft/ImpossibleSDK/blob/main/abi/tiers.json)
[![For Impossible OS](https://img.shields.io/badge/for-Impossible%20OS-1B6FE0)](https://impossibleos.co/)

[Website](https://calculator.impossibleos.co/) · [Impossible OS](https://impossibleos.co/) · [Impossible SDK](https://sdk.impossibleos.co/) · [Impossible Brand](https://brand.impossibleos.co/) · [Impossible Icons](https://icons.impossibleos.co/) · [Impossible Cursors](https://cursors.impossibleos.co/) · [Impossible Wallpapers](https://wallpapers.impossibleos.co/) · [Impossible Sounds](https://sounds.impossibleos.co/) · [Impossible Fonts](https://fonts.impossibleos.co/) · [Impossible Iodine](https://iodine.impossibleos.co/)

</div>

A calculator for Windows 11 and Impossible OS: exact sums, one small file, no waiting.

<!-- /page:head -->

<!-- page:status -->

> [!NOTE]
> **Status: no release yet.** It is being built, and parts of it are missing.

<!-- /page:status -->

## What does it do?

<!-- page:what -->

- Exact numbers: 0.1 plus 0.2 is 0.3, because the engine uses no floating point.
- Light, dark and contrast themes, sharp at any display scale.
- The decimal sign and the groups of digits are those of your Windows settings.
- Click the result to copy the whole exact number, or press Ctrl+C.
- A digit shows within a few milliseconds, and a window that waits uses no processor time.
- Every key of Standard has a keyboard shortcut, with Tab and arrow-key navigation.

<!-- /page:what -->

<!-- page:screenshots -->

<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/standard-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/standard-light.png">
  <img alt="The Standard page of Calculator: the sum 1248 times 1.15 over its result 1,435.20, a row of memory keys, and the keypad with an orange equals key." src="docs/screenshots/standard-light.png" width="320">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/history-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/history-light.png">
  <img alt="The Standard page of Calculator with the History pane beside the keys: four recent sums and their results, newest first, with a button to clear them." src="docs/screenshots/history-light.png" width="560">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/scientific-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/scientific-light.png">
  <img alt="The Scientific page of Calculator: the expression sin(30)+√(16)×2^3 = over its result 32.5 in DEG, a row of memory keys, and the six-column scientific keypad." src="docs/screenshots/scientific-light.png" width="474">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/programmer-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/programmer-light.png">
  <img alt="The Programmer page of Calculator: FF00 OR 2A = over FF2A in HEX with simultaneous HEX, DEC, OCT and BIN values, word-size and signedness controls, and the six-column programmer keypad." src="docs/screenshots/programmer-light.png" width="400">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/keep-on-top-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/keep-on-top-light.png">
  <img alt="The small window of Calculator that stays in front of other windows: the result 1,435.20 over the keys of a plain sum, and a button in the title bar that goes back." src="docs/screenshots/keep-on-top-light.png" width="248">
</picture>

</div>

<!-- /page:screenshots -->

## What works today?

The Standard page works. The others are being built, in the order of [the plan](todo/implementation-plan.md).

✅ works · 🚧 in progress · 📋 planned

| Page | | Today |
| --- | :---: | --- |
| Standard | ✅ | Sums, percent, reciprocal, square, root and memory, by mouse, touch, pen and keyboard. |
| Scientific | ✅ | Expressions, roots, powers, logarithms, trigonometry and radians, with a caret you can move anywhere. |
| Programmer | ✅ | Four bases at once, word sizes, bitwise and shift operations, and a 64-bit toggle grid. |
| Date calculation | 🚧 | Opens with its heading only. Its fields are not there yet; the arithmetic is done and tested. |
| Converter | 📋 | Not in the window yet. The units are done and tested. |
| Settings | 📋 | Not in the window yet. |
| History | ✅ | Recent sums and saved memory beside the keys or over them, with copy, recall and remove. |
| Keep on top | ✅ | Works as a small window in front of other windows. |

[The measurements](docs/performance.md) of its speed and size are limits that every build is held to.

## How do I use it?

- [Standard](docs/guide/standard.md): sums, percent, repeating, memory and copying.
- [Keys](docs/guide/keys.md): every key of the keyboard that does something.
- [Accessibility](docs/guide/accessibility.md): keyboard, contrast, large text, and what is missing.
- [Files and settings](docs/guide/files.md): what Calculator writes, and how to remove it.

## How do I get Calculator?

The icon and the tests need Pillow and NumPy. Install them once, before the last command below: `python -m pip install -r Calculator/tools/ci-requirements.txt`.

<!-- page:get -->

There is no download yet. Build it on Windows or in WSL, with Python 3.12 or newer (in WSL the command is `python3`):

```
git clone https://github.com/rizonesoft/ImpossibleSDK.git SDK
git clone https://github.com/rizonesoft/Calculator.git Calculator
python SDK/tools/bootstrap.py
python SDK/tools/app_build.py Calculator
```

The two folders stand beside each other. The build uses the commit of Impossible SDK that `sdk.json` names.

<!-- /page:get -->

[Building Calculator](docs/building.md) has the rest: the folders, the design and how pictures are compared.

## License

<!-- page:licence -->

GPL-3.0-only. See [LICENSE](LICENSE).

<!-- /page:licence -->

The fonts are under the [SIL Open Font License](assets/fonts/OFL.txt).
