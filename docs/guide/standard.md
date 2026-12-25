# Standard

The Standard page works like a desk calculator: it does each step as soon as you press the next operator.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../screenshots/standard-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="../screenshots/standard-light.png">
  <img alt="The Standard page of Calculator: the sum 1248 times 1.15 over its result 1,435.20, a row of memory keys, and the keypad with an orange equals key." src="../screenshots/standard-light.png" width="320">
</picture>

## How do I do a sum?

Press the keys in the order you say them, then `=`. Each sum below starts with an empty calculator.

| You press | It shows |
| --- | --- |
| `3` `+` `4` `=` | 7 |
| `0.1` `+` `0.2` `=` | 0.3 |
| `2` `+` `3` `×` `4` `=` | 20 |
| `10` `÷` `4` `=` | 2.5 |
| `5` `−` `8` `=` | −3 |
| `1` `÷` `3` `×` `3` `=` | 1 |

The third one is 20 and not 14, because `×` first finishes the sum before it. The last one is 1 again, because the numbers are exact.

## How do percent, squares and roots work?

They act on the number that you just typed. Percent after `+` or `−` is a part of the first number.

| You press | It shows |
| --- | --- |
| `200` `+` `10` `%` `=` | 220 |
| `200` `−` `10` `%` `=` | 180 |
| `50` `×` `10` `%` `=` | 5 |
| `5` `x²` | 25 |
| `9` `√x` | 3 |
| `4` `1/x` | 0.25 |
| `7` `±` | −7 |

## Can I repeat a step?

Yes. Press `=` again, and it does the last step once more.

| You press | It shows |
| --- | --- |
| `2` `×` `3` `=` `=` | 18 |
| `2` `+` `3` `=` `=` | 8 |

## How do I keep a number?

`MS` keeps the number on the display and `MR` brings it back. `M+` adds to it, `M−` takes away from it, and `MC` empties the memory. `MC` and `MR` are pale while nothing is kept. In the middle of a sum `MS`, `M+` and `M−` take what `=` would show, and the sum goes on.

| You press | It shows |
| --- | --- |
| `100` `MS` `200` `+` `300` `=` `MR` | 100 |
| `100` `MS` `40` `M+` `MR` | 140 |
| `100` `MS` `40` `M−` `MR` | 60 |
| `7` `+` `3` `MS` `C` `MR` | 10 |
| `7` `+` `3` `MS` `=` | 10 |

For now, what you keep is gone when you close Calculator; saving memory, history and settings across starts is planned (see [Files and settings](files.md)).

## How do I put a mistake right?

`Backspace` takes away the last digit. `CE` empties the number you are typing, and `C` starts again.

| You press | It shows |
| --- | --- |
| `123` `Backspace` | 12 |
| `5` `+` `12` `CE` `3` `=` | 8 |
| `12` `+` `3` `C` | 0 |
| `1` `÷` `0` `=` | Cannot divide by zero |

After an error the operators are pale. Type a number or press `C`, and go on.

## How do I copy the result?

Click it, press `Ctrl+C`, or press the right mouse button on it and choose Copy. A finger held on it opens the same menu. `Esc`, or a click beside it, closes the menu and copies nothing. You get the whole number, also when the display is too narrow to show it. A result that no decimal number can write exactly, such as a third, is copied as a fraction.

`Ctrl+V` pastes a number as you write it in your region. A point is a decimal point too, unless your region groups digits with points: there `1.234` is one thousand two hundred and thirty-four.

## How do I keep it in front of other windows?

Press the button beside the word Standard. Calculator becomes a small window that stays in front of the others, and your sum goes on where it was. The button at the top of the small window brings the full window back to its old place and size. So does Esc once there is nothing to clear. Each of the two remembers where you put it until you close Calculator.

The small window has the keys of a plain sum. The others, such as percent and memory, still work from [the keyboard](keys.md).

## What if it does not copy or paste?

- **Copied** stands above the result for a moment when it worked. **Copy failed. Try again.** means that Windows did not take it, often because another program was using the clipboard; the result is still there.
- While an error is shown there is nothing to copy, so the menu shows Copy pale.
- **Paste unavailable** means that the clipboard could not be read or holds no text. The number on the display stays.
- A text that is no number, such as two numbers or a word, is refused with a message, and your sum stays as it was.
