# Design proposals

Flaws in the approved design (`design/SPEC.md` and `design/frames/`) recorded for the operator rather than changed without approval. Each entry stays open until the operator accepts or declines it; the Claude Opus design check treats listed items as known approved-design proposals and holds no stamp on them.

- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: operator glyphs (`÷`, `×`, `−`, `+`, `=`) sit 5 to 7 px below the vertical midpoint of their keys; better treatment: centre the glyphs vertically within each key.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the title-bar icon and title and the first-row navigation icon and heading have no common left edge; better treatment: align both icon and label left edges on one vertical grid line.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the right edges of the expression line and the result line differ by about 5 px; better treatment: align both right edges to the same right inset.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the superscript of `x²` is visually heavier than its base `x`, and the radical of `√x` has no top bar; better treatment: match the optical stroke weight of the superscript to `x` and draw a full top bar over `x`.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the result `1,435.20` shows a trailing zero (intentional in `design/SPEC.md`, `design/calculator.html`, and `engine/display.h`, which retains fractional trailing zeros for exact decimal scale, not only the sample fixture); better treatment if the operator chooses to change it: strip trailing fractional zeros on final results.

## Website kit (Impossible SDK program_site.py)

Flaws in the approved shared website template (`tools/program_site.py` and `site/` in Impossible SDK) recorded here for the operator and SDK owner rather than worked around in Calculator.

- `home` at 390 px (light/dark): long `git clone` lines clip at the code block's right edge without a visible scroll cue; better treatment: wrap long command lines at 390 px or show a visible scrollbar or edge fade.
- `home` at 390 and 1280 px (light/dark): the hero icon sits about 17 px right of the title/tagline/buttons left edge due to icon transparent padding; better treatment: offset the hero icon's transparent padding so its visible left edge aligns with the text column.
- `home` at 390 and 1280 px (light/dark): highlight cards render as plain equal-weight sentences with no heading or icon; better treatment: give each highlight card a short bold heading above its sentence.
- `home` at 390 and 1280 px (light/dark): "The two folders stand beside each other" appears before any folder is named and before the command block on mobile; better treatment: name both folders or place the note after the commands.
- `home` and `guide` at 1280 px (light/dark): the header theme toggle symbol is a tiny half-disc much smaller than its button; better treatment: use a centred 16 to 20 px sun/moon or complete half-filled circle icon.
- `guide` at 390 and 1280 px (light/dark): key sequences in tables render as tightly spaced inline code rather than spaced keycaps; better treatment: style inline key tokens in guide tables as spaced keycaps matching prose.
- `guide` at 390 and 1280 px (light/dark): the "It shows" column x-position shifts from table to table; better treatment: apply fixed column proportions across guide tables.
- `guide` at 1280 px (light/dark): the 3-column guide body extends outside the header and footer 64 px margins; better treatment: align all three columns to the header and footer grid.
- `guide` at 1280 px (light/dark): the sidebar vertical divider stops abruptly just below the last link; better treatment: extend the divider the full height of the content or remove it.
- `guide` at 390 px (light/dark): the "On this page" section list is absent on mobile despite long multi-section guides; better treatment: include a collapsible "On this page" list below the intro on mobile.
- `guide` at 390 and 1280 px (light/dark): sidebar guide links are ordered alphabetically rather than by task; better treatment: allow task order (Standard, Keys, Files and settings, Accessibility).
- `docs/screenshots/standard-light.png`, `docs/screenshots/standard-dark.png`, and `home` embed: the top-right title bar omits native Windows 11 minimise, maximise and close buttons (138 x 32) because `Calculator-capture.exe` renders only the client-drawn window and `design/SPEC.md` line 147 leaves Windows' system buttons out; better treatment if desired for product marketing pages: composite native Windows 11 caption buttons onto README and website screenshots.
- `home` at 390 and 1280 px (light/dark): the SDK `program_site.py` screenshot border renders inside the image's box (~318 px vs native 320 px CSS width), softening 1 px edges slightly; better treatment: place any border outside the image so the 2x capture displays at exact 320 px CSS width.
- `home` and `guide` at 1280 px (dark): the "Search docs" placeholder in the SDK header appears fainter than other dark-theme secondary text; better treatment: use the lighter blue-grey secondary text colour so placeholder contrast meets 4.5:1.
- `guide` at 390 px (light/dark): in the SDK guide link block under the header, the highlighted active pill stops about 10 px short of the right edge shared by the divider, tables and text column; better treatment: remove the extra right inset so the two link columns span the full content width.
