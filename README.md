<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="brand/banner-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="brand/banner-light.png">
  <img alt="Impossible Calculator: everyday sums, science, code, dates and conversions in one calculator. Beside the name, its icon and six keys of the standard page." src="brand/banner-light.png" width="100%">
</picture>

<br>
<br>

[![Build and native input](https://github.com/rizonesoft/Calculator/actions/workflows/native-input.yml/badge.svg?branch=main)](https://github.com/rizonesoft/Calculator/actions/workflows/native-input.yml)
[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)
[![C without a C runtime](https://img.shields.io/badge/C-no%20C%20runtime-262D3A)](src/main.c)
[![Windows x64](https://img.shields.io/badge/Windows-x64-0078D4)](app.json)
[![For Impossible OS](https://img.shields.io/badge/for-Impossible%20OS-1B6FE0)](docs/os-roadmap.md)

[Impossible OS](https://impossibleos.co/) · [Impossible SDK](https://sdk.impossibleos.co/) · [Impossible Fonts](https://fonts.impossibleos.co/) · [Impossible Brand](https://brand.impossibleos.co/)

</div>

# Calculator

Calculator does everyday sums on Windows 11 and is made to run on [Impossible OS](https://impossibleos.co/) too. It is one small program file with no C runtime, built on [Impossible SDK](https://sdk.impossibleos.co/), and it answers a key in a few milliseconds.

> [!NOTE]
> **Status: early, no release yet.** The Standard page works. The other pages are being built, and there is nothing to download so far: you build it yourself with one command.

## What works today?

✅ works · 🚧 in progress · 📋 planned

| Page | | Today |
| --- | :---: | --- |
| Standard | ✅ | Sums, percent, reciprocal, square, root and memory, by mouse, touch, pen and keyboard. |
| Scientific | 🚧 | Opens and takes typed sums. Its keys are not there yet. |
| Programmer | 🚧 | Opens and takes typed decimal digits. Its keys, bases and bits are not there yet. |
| Date calculation | 🚧 | Opens with its heading only. The arithmetic is done and tested. |
| Converter | 📋 | Not in the window yet. The units are done and tested. |
| Settings | 📋 | Not in the window yet. |
| History | 📋 | Not in the window yet. |
| Keep on top | 📋 | Not in the window yet. |

On the Standard page:

- **Exact numbers.** 0.1 + 0.2 is 0.3. The [engine](engine/engine.h) uses no floating point.
- **Your theme.** Light, dark and contrast themes, sharp at any display scale.
- **Your region.** The decimal sign and the groups of digits are those of your Windows settings.
- **Copy and paste.** Click the result to copy the whole exact number, or press Ctrl+C and Ctrl+V.
- **Quick and light.** A digit shows in about 3 ms at 150 percent, and an idle window uses no processor time. [The measurements](docs/performance.md) are limits that every build is held to.

What comes next, in order, is in [the plan](todo/implementation-plan.md).

## Build it

You need Windows or WSL on 64-bit x86, Python 3.12 or newer with Pillow and NumPy, and [Impossible SDK](https://github.com/rizonesoft/ImpossibleSDK) in a folder named `SDK` beside this one.

```
python ../SDK/tools/app_build.py .
```

That builds the program and runs its tests. In WSL the command is `python3`. [Building Calculator](docs/building.md) has the rest: the folders, the design and how pictures are compared.

## The family

| | |
| --- | --- |
| [Impossible OS](https://impossibleos.co/) | The operating system these programs are made for |
| [Impossible SDK](https://sdk.impossibleos.co/) | The C kit they are built with |
| [Impossible Fonts](https://fonts.impossibleos.co/) | Selenium UI, the letters and digits in the window |
| [Impossible Brand](https://brand.impossibleos.co/) | The icon, the banner and the colours |

## License

GPL-3.0-only. See [LICENSE](LICENSE). The fonts are under the [SIL Open Font License](assets/fonts/OFL.txt).
