# Calculator design contract

[Live design](calculator.html) · [Frames](frames/) · [Every element](layout.json) · [Checker](check_design.py)

Approved by the operator on 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". It replaces the design of 2026-12-16 whole. It also replaces its demand for zero different pixels, for the reason given under Acceptance.

`calculator.html` is the design and works: open it and use it. This file says what in it is binding and what a page cannot show. Where the two disagree about the look, the page wins; about behaviour, this file wins. Either way the other is corrected in the same commit. All measures are pixels at 96 DPI.

## Window

The window is the Windows 11 window that Impossible SDK gives every program. Nothing of it is drawn here.

- Title bar 32 px high; icon 16 x 16 at x = 16; title at x = 48 in 12/16 Regular; at least 48 px of free space to drag by. Values are those of the SDK's `TitleBar`. Both Date views centre the group including the drag space and native buttons. At 360 px wide the icon starts at x = 52.61, the title at x = 84.61, the navigation button at x = 33 and the page heading at x = 81.
- Minimise, maximise, restore and close are Windows' own, 46 x 32 each, with snap choices on the maximise button. The red of close, the rounded corners of 8 px, the border and the shadow are Windows' too.
- In an inactive window the title is `TextFillColorTertiary`, the icon half as strong and the surface `SolidBackgroundFillColorBase`.
- The surface runs at 160 degrees, dark `#1f2936`, `#1b232f` at 55 percent, `#1a2434`; light `#eef4fa`, `#eaf0f7` at 55 percent, `#e6eef8`. With Windows' transparency on, the SDK's Mica lies under it and it covers 80 percent; with transparency off it covers all. Frames are taken with transparency off.
- Flyouts are acrylic where the SDK has it. In a frame they have a plain fill, `#2b323c` in dark and `#f9fbfd` in light.

## Colours

| Name        | Where                              | Dark        | Light       |
| ----------- | ---------------------------------- | ----------- | ----------- |
| `dialogtop` | Dialog, upper part                 | `#ffffff0d` | `#ffffffff` |
| `flyout`    | Flyout, over acrylic               | `#2b323cf7` | `#f9fbfdfa` |
| `frame`     | Window border, drawn by Windows    | `#4a545f80` | `#1c3a5c4d` |
| `cyan`      | Accent: chosen, on, operators      | `#6be4fb`   | `#006a86`   |
| `orange`    | Second accent: the one thing to do | `#ffa95c`   | `#b64d00`   |
| `key`       | Key, number                        | `#ffffff14` | `#ffffffe6` |
| `key2`      | Key, other                         | `#ffffff0b` | `#ffffff8c` |
| `hot`       | Key under the pointer              | `#ffffff1c` | `#ffffff66` |
| `line`      | Hair line                          | `#ffffff17` | `#0b254017` |

The button that matters most runs from `#ffb267` to `#ff9a3d`, its text is `#231504`. There is at most one in a view. Colours that Windows names are taken from the SDK by name:

| Windows resource                  | Dark        | Light       |
| --------------------------------- | ----------- | ----------- |
| `TextFillColorPrimary`            | `#ffffffff` | `#000000e4` |
| `TextFillColorSecondary`          | `#ffffffc5` | `#0000009e` |
| `TextFillColorTertiary`           | `#ffffff87` | `#00000072` |
| `TextFillColorDisabled`           | `#ffffff5d` | `#0000005c` |
| `SubtleFillColorSecondary`        | `#ffffff0f` | `#00000009` |
| `SubtleFillColorTertiary`         | `#ffffff0a` | `#00000006` |
| `ControlFillColorDefault`         | `#ffffff0f` | `#ffffffb3` |
| `ControlFillColorSecondary`       | `#ffffff15` | `#f9f9f980` |
| `ControlFillColorTertiary`        | `#ffffff08` | `#f9f9f94d` |
| `ControlStrokeColorDefault`       | `#ffffff12` | `#0000000f` |
| `ControlStrokeColorSecondary`     | `#ffffff18` | `#00000029` |
| `ControlStrongStrokeColorDefault` | `#ffffff8b` | `#00000072` |
| `ControlAltFillColorSecondary`    | `#00000019` | `#00000006` |
| `SolidBackgroundFillColorBase`    | `#202020ff` | `#f3f3f3ff` |
| `LayerFillColorDefault`           | `#3a3a3a4c` | `#ffffff80` |
| `CardBackgroundFillColorDefault`  | `#ffffff0d` | `#ffffffb3` |
| `CardStrokeColorDefault`          | `#00000019` | `#0000000f` |
| `DividerStrokeColorDefault`       | `#ffffff15` | `#0000000f` |
| `SurfaceStrokeColorFlyout`        | `#00000033` | `#0000000f` |
| `SurfaceStrokeColorDefault`       | `#75757566` | `#75757566` |
| `SmokeFillColorDefault`           | `#0000004d` | `#0000004d` |

The theme follows Windows until the person chooses one. In a Windows contrast theme only system colours are used: text on window, highlight for what is chosen, button colours for keys and buttons, grey text for what is disabled. Nothing may be told by colour alone. The waiting operator has its ring, a disabled key the grey text.

## Type and symbols

- Selenium UI in Light, Regular, Semibold and Bold, embedded from Impossible Fonts. Body is 14/20, small 12/16, the first row's heading 18/24 Semibold, a dialog's heading 20/28 Semibold. All numbers that change have digits of one width.
- Every symbol is an Impossible Symbol of the pinned SDK, 16 px in menus and buttons, 18 px in the first row except for the 16 px navigation symbol on both Date calculation views. `check_design.py --symbols` compares the page with the SDK commit it names. The program's own icon comes from Impossible Brand through `identity/`.

## Controls

Buttons, switches, fields, menus, dialogs and cards are the SDK's, with the measures of WinUI: button 32 high, radius 4; menu item 32 high in a flyout of radius 8 that opens 4 px below its button and stays inside the window; dialog at most 360 wide over a smoke layer, with its buttons sharing the width. Rest, pointer over, pressed, disabled and focus come with them. Focus is a 2 px ring, 1 px outside, shown for the keyboard only.

Escape closes what was opened last: menu, then dialog. A click beside a menu closes it. After closing, the focus is back where it was.

## Layout

The window is as large as its page: Standard 320 x 481, Scientific 474 x 528, Programmer 400 x 589, Converter, Date calculation and Settings 360 wide, the small window 248 x 305. The pane adds 240. These are also the least sizes; larger ones are allowed but for the small window, whose width may grow to 400.

Every page starts with a row of 40: menu button, heading, the page's own buttons, and at the right the button for history where there is one. The page has 9 px at its sides and below.

## Pages

- **Standard.** Expression 15 px in a line of 24, right-aligned, secondary. Result 43/58 Semibold; a long one gets smaller by whole pixels down to 15 and then scrolls. Memory row 34 high with MC, MR, M+, M− and MS; MC and MR are disabled while memory is empty. Then the keypad. A click on the result copies it, and the expression's line says Copied for 900 ms. When clipboard copy or paste contention lasts 250 ms or more across Standard, Scientific, Programmer, or the small window, the same 24 px secondary expression line shows "Copying… Press Esc to cancel" or "Pasting… Press Esc to cancel" (U+2026, 15 px Regular Selenium UI, right-aligned, TextFillColorSecondary, IM_SLOT_COLOR_WINDOW_TEXT in High Contrast, shrinking by whole pixels down to 11 px under text scaling or narrow width, zero new row, zero moved keys, zero icon, zero animation), with zero flash below 250 ms. Pressing Escape cancels the pending retry without clearing the operand (respecting open menu, dialog, and tooltip precedence), staying silent below 250 ms and reporting "Copy cancelled" or "Paste cancelled" once announced (or "Copied" if an irreversible copy already published).
- **Scientific.** The first row holds two subtle `40 x 36` icon buttons right before `History and memory` (decided by Oliver Grant, 26 December 2026, request `1798278062216699-f9183d`, never attributed to Derick): `Undo` (`IM_ICON_UNDO` `0xE7A7`, `x = width - 128`, 18 px symbol, `radius = 4`) and `Redo` (`IM_ICON_REDO` `0xE7A6`, `x = width - 86`, 18 px symbol, `radius = 4`), with 2 px gaps, zero new colour, zero new row and zero moved keys; disabled state uses `TextFillColorDisabled` (`IM_SLOT_COLOR_GRAY_TEXT` in High Contrast) on both button and symbol and is skipped in focus traversal. Each button carries a dynamic WinUI `ToolTip` (`"Undo <op> (Ctrl+Z)"` / `"Redo <op> (Ctrl+Y, Ctrl+Shift+Z)"`) naming the operation when enabled and `"Nothing to undo"` / `"Nothing to redo"` when empty, reachable via pointer/pen hover, keyboard focus and non-activating 450 ms touch/pen long-press. Scientific keeps one time-ordered undo/redo history of expression changes and Memory `M+`/`M−` updates shared by the first-row buttons, the Result context menu and `Ctrl+Z`/`Ctrl+Y`/`Ctrl+Shift+Z`; caret moves, focus changes, closing or reopening the pane and failed pastes add nothing to it. Scientific's Result context menu holds four items: `Copy` (`Ctrl+C`), separator, `Undo` (`Ctrl+Z`, operation label when enabled) and `Redo` (`Ctrl+Y`, operation label when enabled), with accessible descriptions carrying the disabled reason and `Ctrl+Shift+Z`. The whole expression stands where the result will be, with a caret. While editing a valid unfinished non-literal expression with Live preview on, the existing 24 px secondary expression line above shows `= ` followed by the formatted preview (right-aligned, 15 px Regular, `TextFillColorSecondary`, tabular numerals, no new row and no moved keys); bare numeric literals, empty input, incomplete expressions, errors, budget aborts and the disabled state leave that line empty, and a copy notice covers it temporarily without losing the preview. A preview wider than the line shrinks by whole pixels down to 11 px and then scrolls independently of the expression caret, showing the leading `=`, sign and most significant digits by default with a 2 px accent rail and a non-overlapping 32 DIP hit band. On a Scientific error, the existing 82 px readout area keeps the editable expression in a 38 px upper row (22 px Semibold `TextFillColorPrimary`, right-aligned, 7 px side inset, highlighting the offending token or span with a 28 px `SystemFillColorCritical` tint plus 2 px underline and placing a 2 px accent caret immediately after it) and shows the contextual diagnostic hint in the 44 px lower row (18 px Semibold `SystemFillColorCritical`, `c->ink` in High Contrast, shrinking by whole pixels down to 11 px and scrolling horizontally with a 2 px accent rail when still wider), and disables `M+`, `M−` and `MS` in the memory row (`TextFillColorDisabled`, grey text in High Contrast), with no new colour, no new row and no moved keys. Equals closes open brackets, moves the expression up and shows the result. The next digit starts anew, the next operator goes on with the result. DEG or RAD stands beside the heading and switches.
- **Programmer.** Four rows for HEX, DEC, OCT and BIN; the chosen one is bold with a bar of 3 x 16 and is the base of typing. Digits are in groups of four, decimal ones of three. Below: keypad or bits, a quiet read-only `Carry 0` or `Carry 1` status indicator (`13 px` Selenium UI with tabular digits, reserved at the wider of Regular 400 and Semibold 600 so transitions never shift neighbours in Keypad or Bits views including while a rotation is pending; Regular `TextFillColorSecondary` when `0`, Semibold `cyan` when `1`; in High Contrast both states use `IM_SLOT_COLOR_WINDOW_TEXT` on `IM_SLOT_COLOR_WINDOW` distinguished by digit and weight; wrapping onto a dedicated non-interactive right-aligned sub-row when measured widths would collide under text scaling or narrow width; zero extra Tab stops), signed or unsigned, and QWORD, DWORD, WORD or BYTE. The shift keys «, », ROL and ROR default to logical shifts and circular rotations; two independent persistent mode preferences (decided by Oliver Grant, 26 December 2026, request `1798278062216699-f9183d`, never attributed to Derick) persist via Store across restarts, `C`, `CE`, errors, base/word-size/signedness/Bits switches, history recall, and `Ctrl+Z` narrowing undo: right shift (`»` or `ASR`) and coupled rotation (`ROL`/`ROR` or `RCL`/`RCR`). Their context menu (by right click, pen barrel, long press or Shift+F10) uses radio items showing the checked active mode and shortcut hints (`Logical shift right` / `LSR · F3`, `Arithmetic shift right` / `ASR · F3`; `Rotate left` / `ROL · F4`, `Rotate left through carry` / `RCL · F4`, separator, `Rotate left 1 bit through carry` / `Ctrl+Shift+L`; `Rotate right` / `ROR · F4`, `Rotate right through carry` / `RCR · F4`, separator, `Rotate right 1 bit through carry` / `Ctrl+Shift+R`); selecting a radio item sets the mode and executes that operation, and items stay disabled during error states. `F3` and `F4` toggle right-shift and rotate modes on Keypad without mutating any pending operation (refused in Bits view with `"Switch to Keypad to change shift mode"` on the secondary expression line, and refused during error states); the pending cyan ring lights only when `pending` matches the key's displayed mode. `Ctrl+Shift+L` and `Ctrl+Shift+R` (and the 1-bit menu commands) perform an atomic single-bit `RCL 1` or `RCR 1` preserving active modes. In High Contrast, mode is conveyed by key text and radio checkmarks (never colour alone). The `Programmer shift` reference state shows `80 ASR 1 =`, `RCL 1 =`, and pending `ASR` in unsigned BYTE HEX (`80`, `Carry 1`, keys `ASR` with pending ring, `RCL`, and `RCR`). Bits are 16 groups of four, 64 at the upper left, with the number of the lowest bit under each group; bits beyond the word size are disabled.
- **Converter.** Two values of 40/50, the one that is typed on Semibold and the other Light, each with its unit in a menu. A click on the other value types there. Below, "About equal to" with up to three more units: the first in the table's order whose value lies between 0.01 and 1,000,000. The twelve categories and 101 units are those of `engine/units.c`.
- **Date calculation.** "Difference between dates" gives years, months, weeks and days, and under it the days alone. "Add or subtract days" adds years first, then months, then days; after each step a day the month does not have becomes its last. The difference is found the same way, so that adding it to the earlier date gives the later. Dates are written and read in the system's form; the calendar starts with the system's first day of the week, marks today by fill and the chosen day by a ring.
- **Settings.** Theme, Group digits, Angle, Live preview, Keep history, About. Each acts at once.
- **Small window.** Standard without first row, memory and the row of percent, reciprocal, square and root (these stay on the keyboard); keys 36 high with gaps of 3; result 32/44. Its button in the title bar goes back.

## Keypads

Keys have a radius of 6 and gaps of 4 and are at least 43 high. In a larger window all grow evenly, and their type by the same share, at most twice.

```text
Standard       % CE C ⌫ / 1/x x² √x ÷ / 7 8 9 × / 4 5 6 − / 1 2 3 + / ± 0 . =
Scientific     sin asin % CE C ⌫ / cos acos 1/x x² √x ÷ / tan atan 7 8 9 × / log 10ˣ 4 5 6 − / ln eˣ 1 2 3 + / π e ± 0 . = / ( ) xʸ n! |x| mod
Programmer     AND OR XOR NOT CE ⌫ / A B « » C ÷ / C D 7 8 9 × / E F 4 5 6 − / NAND NOR 1 2 3 + / ROL ROR ± 0 mod =
Converter      7 8 9 ⌫ / 4 5 6 CE / 1 2 3 ⇅ / ± 0 .
```

Digits are 21 Semibold on `key`, operators cyan 23, words 14 to 16 on `key2`, equals 25 Semibold on orange. The operator that waits for a number has a cyan ring of 1.5 until the next digit. In Programmer the digits a base does not have are disabled; C under « » is Clear and C beside D is the digit.

A key acts on release. Leaving it, losing the focus or pressing Escape cancels it. Digits and Backspace repeat after 450 ms, every 75 ms. A pressed key scales to 97 percent at 86 percent brightness. In Light the keypad overrides `hot` with opaque white on hover and uses a continuous 1 px `#0b25400d` outline at rest.

## History and memory

Two tabs in one pane: beside the keys, 240 wide, or over the lower 62 percent. Opening it makes a window that is too narrow wider, to the right and else to the left, until the page keeps its least width beside it (560 in Standard, 714 in Scientific, 640 in Programmer). Where the work area of the screen has no room for that, it lies over the keys. Closing it gives the width back. Made narrower than that by hand it goes over the keys, made wider it goes beside them. In the page the browser's window stands for the screen. Newest first, up to 1,000 entries in history and 100 in memory. A click on a result uses it again; Copy and Remove appear under the pointer, with the focus and by long press. In the Memory tab (decided by Oliver Grant, 26 December 2026, request 1798278062216699-f9183d), every saved entry reserves a right-aligned action-strip row below the value (4 px below, 4 px gaps, 8 px bottom padding) so revealing actions never shifts entries below. Hovering, focusing, or long-pressing an entry shows four 32 x 32 DIP subtle buttons: M+ (12 px Semibold), M− (12 px Semibold), Copy (16 px symbol), and Remove (16 px Clear cross symbol, aligned vertically on the same axis as Clear all's bin), keeping the value unobscured at full row width (207 DIP in the 240 DIP pane). In an error state, M+ and M− are disabled (`TextFillColorDisabled`, or gray text in High Contrast). At rest, a 1 px hairline divider (`--line` / `rule`, inset 10 px left and right) separates consecutive Memory entries below the reserved strip and hides while a row's hover or focus card is shown. Delete at the right clears the shown list. Empty lists say "There’s no history yet." and "There’s nothing saved in memory." Turning Keep history off asks first when there is one.

## Navigation

The pane is 262 wide and slides over the page in 200 ms. Calculator: Standard, Scientific, Programmer, Date calculation. Converter: Length, Weight and mass, Temperature, Area, Volume, Speed, Time, Data, Energy, Power, Pressure, Angle. Settings is fixed at the bottom. The current one has the bar.

## Numbers

Exact arithmetic of the engine, shown in the system's form for decimal sign, groups and digits. The minus is a true minus sign. Copy gives the whole exact number, without groups; paste reads the system's form and plain numbers. Errors are the engine's: "Cannot divide by zero", "Result is undefined", "Invalid input", "Overflow", "Unfinished expression". Scientific also shows contextual diagnostic hints where the cause is known: missing operands ("Enter a number after <op>", "Enter a value inside ()", "Enter a value for <fn>()", "Enter a number here"), unknown functions ("Unknown function: <name>"), wrong argument counts ("<fn> expects 1 argument", "root expects 2 arguments"), and invalid domains ("sqrt requires value ≥ 0", "ln requires value > 0", "log requires value > 0", "asin requires −1 to 1", "acos requires −1 to 1", "Factorial requires whole number ≥ 0", "root degree cannot be 0", "Even root requires value ≥ 0", "Negative base needs integer power"), falling back to "Invalid input" or the engine message for unexplained errors. They stand where the result stands and the next key goes on.

The page counts in floating point. Where its last digits differ from the engine's, the engine is right; in the fixtures they are equal.

## Keyboard, touch and screen reader

- Digits, operators, Enter or =, Escape for C, Delete for CE, Backspace. Ctrl+C, Ctrl+V. Alt+1 to Alt+4 for the four calculators, Alt+H for the pane, F9 for ±, R for 1/x and Q for x² in Standard. Ctrl+M, Ctrl+P, Ctrl+Q, Ctrl+R and Ctrl+L are MS, M+, M−, MR and MC.
- In Scientific letters are typed as they are: `sin(30)`, `cbrt(8)`, `root(3, 8)`, `ans`; `Ctrl+K` inserts `π`, `Ctrl+Z` undoes, `Ctrl+Y` and `Ctrl+Shift+Z` redo, and the first-row `Undo` and `Redo` buttons plus Scientific's Result context menu expose live availability, operation labels and disabled reasons.
- In Programmer A to F are digits and `& | ^ ~ < > %` are AND, OR, XOR, NOT, left shift, the active right shift, and mod; `L` and `R` activate the active left and right rotate mode; `F3` and `F4` toggle persistent right-shift (`»`/`ASR`) and rotate (`ROL`/`ROR` vs `RCL`/`RCR`) modes on Keypad (refused in Bits view and error states); `Ctrl+Shift+L` and `Ctrl+Shift+R` perform an atomic single-bit rotate left or right through carry.
- Tab goes through the first row, result, memory, keypad and pane; arrows move inside each. Every target is at least 32 high.
- A result is told once when it is there. Symbols are told as words: "times", "square root", "Backspace". Programmer tells the base.


## Scale and contrast

Right from 100 to 300 percent, on screens of unlike scale and in all four Windows contrast themes. A box is its measure times the scale, rounded once at its edges, so that neighbours never overlap or part. Lines stay at least one real pixel. Text is laid out at its real size and never stretched. Larger text in Windows makes rows grow; nothing is cut.

## Keeping

Everything is kept in one file in the person's own program folder, saved as it happens and replaced in one step. A damaged file is set aside, told once and never in the way of a start. Nothing is sent anywhere.

## Left out on purpose

A currency converter, because rates need the internet, and graphing. The operator left both out on 2026-12-17.

## Acceptance

`python3 tools/check_native.py <state...>` draws the built program in each state and both themes, with the clock stopped, transparency off, reduced motion, 96 DPI and grey text smoothing, and gives frames and layout to `design/check_design.py --candidate`. A state passes when all four parts pass:

1. **Layout is exact.** Every element of `design/layout.json` is there and no other. Its box is within half a pixel; its text, size, weight, radius, ink and fill are equal.
2. **Every text and symbol is drawn.** Of the ink of each one that nothing covers, at most 60 percent may be missing or strange; an erased one measures 73 percent and more, a correct one at most 43.
3. **Fills are exact.** Away from text, symbols and edges no more than 0.75 percent of the pixels differ by more than 2 of 255.
4. **The whole frame is equal but for the smoothing of text.** At most 6.5 percent of the pixels differ by more than 16, 3.5 percent by more than 48 and 1 percent by more than 96, and the mean is at most 3.5.

Two correct renderers never smooth a letter alike, so a demand for zero different pixels can only be met by shipping the picture. The limits are about 1.5 times the most that was measured between Chromium on Linux and Edge on Windows with Windows' own text, over every state and both themes on 2026-12-17. All 30 Windows frames pass them. They are never raised to let a frame pass. The checker first proves itself: the same frame moved by one pixel, made three steps lighter, with a text erased, or with an element moved, missing or added has to be refused. The system buttons (138 x 32, top right) are Windows' and are left out.

While the program is being built, `--below-title` leaves out the title bar until the SDK's is hosted, and `--within` compares one element whose neighbours do not exist yet. The finished program passes every state without either.

Motion, sound, speed, scales, contrast and the screen reader are proved by the tests that `todo/` names.

| State | What it shows |
| --- | --- |
| Standard | 8 × 120 =, 24 × 12 =, 960 + 288 =, × 1.15 =: 1,435.20 |
| Clipboard pending | Standard with 1,435.20 showing "Copying… Press Esc to cancel" on the secondary line |
| History pane | The same, with the pane beside the keys |
| Memory pane | Two values, 1,435.20 and 288 |
| Memory actions | Memory pane with the first saved value showing its M+, M−, Copy and Remove strip |
| Narrow history | The pane over the keys, on a screen without room beside them |
| Scientific | sin(30)+√(16)×2^3 = 32.5 in degrees |
| Scientific preview | sin(30)+√(16)×2^3 in degrees while editing, showing = 32.5 above and the caret |
| Scientific error | sin(30+)+2^3 in degrees after =, showing "Enter a number after +" and the marked + |
| Scientific undo | sin(30)+√(16)×2^3 = undone once, showing = 32.5 preview and both Undo and Redo enabled |
| Programmer | FF00 OR 2A in HEX, QWORD, signed |
| Programmer bits | The same as DWORD, bit by bit |
| Programmer carry | FF + 1 = in HEX, BYTE, unsigned, showing 0 and Carry 1 |
| Converter | 26.2 miles in kilometres |
| Date calculation | 17 December 2026 to 8 August 2028 |
| Add to a date | One month after 17 December 2026 |
| Calendar | Choosing the first date |
| Inactive window | Standard while another window has the focus |
| Navigation | The pane over Standard |
| Settings | All five |
| Keep on top | The small window |

The states are fixtures for the checker. A new person never sees their numbers, times or entries, and a release cannot be started in one.

## How to change the design

Change `calculator.html`, look at it, run `python3 design/check_design.py --write`, correct this file and commit the three together. A change of look needs the operator. `python3 design/check_design.py` replays the page and has to pass before and after.

## Licences

Selenium UI is under the SIL Open Font License 1.1, Impossible Symbols and the measures of WinUI under the MIT licence. Their notices go into the archive. The design itself is GPL-3.0-only, like the program.
