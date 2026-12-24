# Design proposals

Flaws in the approved design (`design/SPEC.md` and `design/frames/`) recorded for the operator rather than changed without approval. Each entry stays open until the operator accepts or declines it; the Claude Opus design check treats listed items as known approved-design proposals and holds no stamp on them.

- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: operator glyphs (`÷`, `×`, `−`, `+`, `=`) sit 5 to 7 px below the vertical midpoint of their keys; better treatment: centre the glyphs vertically within each key.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the title-bar icon and title and the first-row navigation icon and heading have no common left edge; better treatment: align both icon and label left edges on one vertical grid line.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the right edges of the expression line and the result line differ by about 5 px; better treatment: align both right edges to the same right inset.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the superscript of `x²` is visually heavier than its base `x`, and the radical of `√x` has no top bar; better treatment: match the optical stroke weight of the superscript to `x` and draw a full top bar over `x`.
- `design/frames/standard-light.png` and `design/frames/standard-dark.png`: the result `1,435.20` shows a trailing zero (intentional in `design/SPEC.md`, `design/calculator.html`, and `engine/display.h`, which retains fractional trailing zeros for exact decimal scale, not only the sample fixture); better treatment if the operator chooses to change it: strip trailing fractional zeros on final results.
