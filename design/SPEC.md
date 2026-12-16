# Impossible Calculator visual contract

Approved interactive design, 2026-12-16. [Open the offline preview](calculator.html). [Original concept](calculator.png) shows both themes. The interactive preview supersedes the illustration wherever they differ, including the title controls and height. The twelve [reference frames](frames/) fix the exact pixels of the approved states. Use this contract over historical sizes and spacing in docs/os-roadmap.md. Preserve the exact C engine, native Impossible UI, accessibility and OS integration. Never ship the demo history, JavaScript arithmetic, page background or a screenshot as the application.

## Standard

![Standard dark](frames/standard-compact-dark.png)

At 96 DPI the app surface is 320 × 478, including its 36 px title strip. Use the 18 px identity icon at (12,9), 8 px gap, Calculator at 12 px, cyan M only for stored memory and the theme button at right. Retain native move, resize, minimize, maximize and close commands. The desktop, exterior shadow and system-owned frame outside this surface do not enter the comparison.

Use half-open coordinates from the top left. The 38 px navigation strip starts at y=36 with a 17 px bold mode picker, chevron and right history toggle. Right align the 16 px expression at y=74 in 27 px and the 43 px semibold result at y=101 in 56 px with tabular digits and -1 px tracking. Inset 9 px inside the column gutter for the expression and 7 px for the result. Fit long values without losing digits and keep the expression end visible. Activate the result to copy, confirm briefly and preserve the value on failure.

The memory strip is y=157..190 inclusive with a 1 px top rule. Distribute MC, MR, M+, M− and MS evenly in 12 px bold. Empty memory disables MC and MR at 45% opacity. Separate its geometry from the numeric grid. Keep large accessible hit targets without overlapping adjacent rows.

The grid starts at (9,191), width 302, six rows of height 43, 4 px gaps both axes and a 9 px bottom inset. Use four equal 72.5 px tracks. Compute edges from the shared origin before rounding. First row x boundaries are 9, 82, 86, 158, 162, 235, 239, 311. Scale logical edges by DPI/96 once. Hit testing, focus, painting and touch use the same geometry. This replaces the earlier 2 px gap and uniform memory row in the window implementation.

| Left | Centre left | Centre right | Right |
| --- | --- | --- | --- |
| % | CE | C | Backspace icon |
| 1/x | x² | √x | ÷ |
| 7 | 8 | 9 | × |
| 4 | 5 | 6 | − |
| 1 | 2 | 3 | + |
| ± | 0 | . | = |

## Finish and interaction

| Role | Dark | Light |
| --- | --- | --- |
| Surface | #1e2936 | #edf2f6 |
| Text | #edf6ff | #182839 |
| Secondary | #b3c5d6 | #54667a |
| Numbers | #384757 | #ffffff |
| Functions | #293746 | #e0e8ef |
| Operators and active tab | #6be4fb | #007896 |
| Rule and hover overlay | #ffffff18 | #11253e19 |

Use 15 px outer and 7 px key radii, inset 1 px top highlight and 0 1px 1px #0002 shadow. Use Lato Regular, Semibold and Bold metrics. Digits, sign and decimal are 21 px semibold. Functions are 17 px regular. Operators are 24 px regular. Equals uses a top-to-bottom #ffac5c to #ff9135 gradient and #202937 24 px bold type (Liberation Sans Bold in the capture). Use the 20 px Regular Impossible Symbols from the pinned SDK for theme (IM_ICON_BRIGHTNESS in dark and IM_ICON_QUIET_HOURS in light), history (IM_ICON_HISTORY), clear (IM_ICON_DELETE) and the picker (IM_ICON_CHEVRON_DOWN_SMALL). Check the offline artwork with `python3 design/check_symbols.py`. Backspace uses Iodine 1.001 U+E94F CalculatorBackspace from Impossible Fonts at 686567764f837b7691c09e261bf5e87e28851996, one 20 px em. The offline preview embeds its outline. Use the shared glyph in native controls and preserve the accessible name. Use SDK theme roles and controls. If reusable styling is missing, supply it in Impossible SDK.

Hover uses the rule overlay, press moves down 1 px at 88% brightness, focus uses a 2 px inset accent outline. Cancel on pointer exit, maintain keyboard and numpad parity and preserve state on theme changes. Use system colours in high contrast. Errors stay readable and recover with clear or fresh input.

## History and memory

![History light](frames/standard-history-light.png)

Opening the pane adds 240 px at right below the title without moving keys. Pane height 442, 1 px left rule, 14 px horizontal padding, white overlay #ffffff06 dark or #ffffff50 light. Use a 38 px tab row, 3 px active underline, clear button and scrollable newest-first rows. Expressions are 14 px secondary and values 22 px bold. Selecting an expression restores editable operands. Selecting a result recalls it into the current input. Memory supports store, recall, add, subtract and clear. Keep individual removal available through a row command. Verify empty, disabled, clear and restored states. For narrow layouts stack a 245 px pane below at widths up to 585 px (740 Scientific), with scrolling when needed.

## Scientific

![Scientific dark](frames/scientific-compact-dark.png)

474 × 525 compact, 714 × 525 expanded. Keep the display and memory bands. Six equal tracks in 456 px, same gaps. Prefix the six Standard rows with sin/asin, cos/acos, tan/atan, log/10ˣ, ln/eˣ and π/e respectively. A seventh row at y=473 has xʸ, n! and mod spanning two tracks each. DEG/RAD sits beside the picker. Retain full expression input, parentheses and extra functions through secondary controls and shortcuts without displacing the reference keys.

Programmer and Converter inherit the shell, palette, type and interaction. Their mode-specific layouts have no approved pixel reference. Verify their native controls separately and never claim exact image parity for those layouts.

## Pixel acceptance

Capture actual native UI at 100% scale, sRGB, English, decimal point and comma grouping. Use deterministic test state only. The originals were captured from calculator.html in Chromium 159.0.8154.6 at device scale 1, viewport 900 × 680 (900 × 681 Scientific), pointer at (0,0), no focus ring, article bounds only. Use the same backdrop at the rounded corners. Freeze the frames. Never replace a reference with implementation output.

1. Use the test fixture 8 × 120 = 960, 24 × 12 = 288, 960 + 288 = 1,248 and 1,248 × 1.15 = 1,435.20 in that order. Preserve the displayed trailing zero. Start with empty memory. Production starts empty or restores the user's data.
2. For each mode capture compact, open History, then store the result with MS and select Memory. Capture each state in dark and light. Names follow `frames/{standard,scientific}-{compact,history,memory}-{dark,light}.png`. Use a fresh fixture for each mode.
3. Compare the native capture against the corresponding frame at original dimensions, pixel for pixel. Require identical size and zero differing pixels. No masks, resizing, tolerance or substituting browser renders for native evidence. Record the candidate, theme, DPI, mode, state, actual PNG, mismatch count and difference image. Report any font, antialiasing or SDK discrepancy as a failure until resolved.
4. Exercise 125%, 150%, 200% and 300%, high contrast, narrow stacking, long results, pointer, touch and keyboard separately. Verify scaled edges, focus, no clipping and complete actions. These checks supplement the 96 DPI comparison.
