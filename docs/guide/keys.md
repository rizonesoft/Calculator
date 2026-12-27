# Keys

Everything on the Standard page can be done with the keyboard, and the numbers next to it work as well.

## Which key presses which button?

| Keyboard | Button |
| --- | --- |
| 0 to 9 | `0` to `9` |
| . or , or your decimal sign | `.` |
| + | `+` |
| - | `−` |
| * | `×` |
| / | `÷` |
| Enter or = | `=` |
| % | `%` |
| R | `1/x` |
| Q | `x²` |
| @ | `√x` |
| F9 | `±` |
| Backspace | `⌫` |
| Delete | `CE` |
| Esc | `C` |
| Ctrl+M | `MS` |
| Ctrl+R | `MR` |
| Ctrl+P or Ctrl++ | `M+` |
| Ctrl+Q or Ctrl+- | `M−` |
| Ctrl+L | `MC` |

Hold Backspace to repeat it.

## Which keys work in the whole window?

| Keyboard | What it does |
| --- | --- |
| Alt+1 | Opens Standard |
| Alt+2 | Opens Scientific |
| Alt+3 | Opens Programmer |
| Alt+4 | Opens Date calculation |
| Tab, Shift+Tab | Goes to the next button, or back |
| Arrow keys | Go from button to button once one is chosen |
| Enter, Space | Press the chosen button |
| Ctrl+C | Copies the result |
| Ctrl+V | Pastes a number |
| Left, Right | Move a number that is too long for the display |
| Home, End | Show the start or the end of such a number |
| Esc | Lets go of a held button, or cancels a pending clipboard retry without clearing the operand |
| Menu key, Shift+F10 | Opens the menu of the result once it is chosen; Esc closes it |
| Esc in the small window | Clears a sum as `C` does, and goes back to the full window once nothing is there |
| Alt+H | Opens or closes the history and memory pane |
| Ctrl+Z | Undoes in Scientific's unified history, the pane (on Standard or Programmer), or Programmer narrowing |
| Ctrl+Y, Ctrl+Shift+Z | Redoes in Scientific's unified history (expression edits and Memory M+ or M- updates) |
| Ctrl+Shift+Left, Ctrl+Shift+Right, Ctrl+Shift+Home, Ctrl+Shift+End | Scrolls a clipped Scientific live preview without moving the expression caret |

Standard, Scientific, and Programmer have their buttons so far. In the Memory tab, `Left` and `Right` move between a row's `M+`, `M−`, `Copy`, and `Remove` actions, `Up` and `Down` keep `M+` or `M−` selected across rows, and `Ctrl+Z` undoes the last per-entry `M+` or `M−` update right after clicking or tapping it until the next calculator edit. When clipboard copy or paste contention lasts 250 ms or more, the secondary expression line shows `Copying… Press Esc to cancel` or `Pasting… Press Esc to cancel`, and pressing `Esc` cancels the retry (`Copy cancelled` or `Paste cancelled` once shown) without clearing the operand. In Scientific, valid unfinished non-literal expressions show a live `= <preview>` on the secondary expression line above without moving keys (and pressing `Ctrl+Shift+Left`/`Right`/`Home`/`End`, or tapping/dragging its 32 DIP band when clipped, scrolls the preview independently of the caret). In Scientific error states, `Ctrl+Shift+Left`/`Right`/`Home`/`End` and pointer or touch dragging on the diagnostic hint scroll a clipped error hint without dismissing it or moving the expression caret, while a short click or tap dismisses the error. In Scientific, `Ctrl+Z` undoes and `Ctrl+Y` or `Ctrl+Shift+Z` redoes in one time-ordered history covering both expression changes and Memory `M+`/`M−` updates, shared by the first-row `Undo` and `Redo` buttons (with operation-aware tooltips reachable by hover, focus, and non-activating 450 ms touch/pen hold) and Scientific's 4-item Result context menu (`Copy`, separator, `Undo`, `Redo`); caret moves, focus changes, closing/reopening the pane, and failed pastes add nothing to it, and Scientific `Ctrl+Z` does not fall back to History/Memory pane undo when Scientific's history is empty. `Ctrl+K` continues to insert `π`. In Programmer, `A` to `F` type hex digits, `& | ^ ~ < > % N O L R` trigger bitwise and shift operations (`>`, `L`, and `R` follow the active persistent right-shift and rotate mode), `F3` toggles right shift (`»` vs `ASR`) and `F4` toggles coupled rotation (`ROL`/`ROR` vs `RCL`/`RCR`) on Keypad without changing any pending operation (refused in Bits view and error states), `Ctrl+Shift+L` and `Ctrl+Shift+R` perform an atomic single-bit rotate left or right through carry (also in the `ROL`/`ROR` context menus beside radio mode items with `F3`/`F4` hints), `F5` to `F8` switch bases, `F2` cycles word size, and `Ctrl+Z` undoes the last word-size narrowing (while History or Memory pane focus keeps `Ctrl+Z` on pane undo). The read-only `Carry 0` / `Carry 1` indicator in the strip shows addition carry-out, subtraction borrow-out, the last bit shifted or rotated out, and the bit rotated through `RCL` or `RCR`; `C` or `Esc`, Programmer history recall, and error recovery clear it, while `CE` preserves it and persistent shift/rotate modes. The other pages open, and are [being built](../../README.md).
