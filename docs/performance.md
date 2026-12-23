# Speed and resources

Calculator answers a hover in about 2 ms and a clicked digit in about 3 ms at 150 percent. The build of 2026-12-22 16:06 needed over 200 ms for each. `tests/limits.json` holds the limits and `tests/test_limits.py` measures the real program against them, so a slow or wasteful build fails.

## Before and after

Measured on 2026-12-23 one after another with the same probe: Windows 11, Intel Core i5-11600K, 144 DPI (150 percent), a Standard window on a private desktop, other work running. Times are the median of 27 inputs, of 21 whole redraws and of five starts.

| | Before | The SDK's cheaper corners alone | Now | Limit |
| --- | --- | --- | --- | --- |
| Calculator commit | a00befb | c89eec8 | the commit that adds this file | |
| SDK commit | 73a19242 | 5d562437 | 5d562437 | |
| Hover to picture | 213.7 ms | 30.8 ms | 1.6 ms | 50 ms |
| Press to picture | 245.7 ms | 42.6 ms | 13.5 ms | 50 ms |
| Digit to picture | 208.0 ms | 30.4 ms | 3.3 ms | 50 ms |
| Operator to picture | 210.6 ms | 31.0 ms | 2.9 ms | 50 ms |
| Whole redraw | 198.3 ms | 30.1 ms | 12.8 ms | none |
| Start to first keys | 261.4 ms | 186.8 ms | 187.3 ms | 500 ms |
| Processor time in 10 idle seconds | 0 ms | 0 ms | 0 ms | 0 ms |
| Private memory after 1,000 actions | 8,454,144 | 8,519,680 | 9,465,856 | 10,412,441 |
| Memory growth, 100 to 1,000 actions | 1,036,288 | 1,110,016 | 790,528 | 1,048,576 |
| Growth of handles | none | none | none | 0 |
| Growth of GDI and USER objects | none | none | none | 0 |
| Program size in bytes | 3,441,152 | 3,444,224 | 3,449,344 | 3,793,715 |

The kept background costs about 0.9 MB of memory. That is the price of the faster redraw.

## What the numbers do not say

- The growth in memory is not a leak: a run of 10,000 actions rose to 11.2 MB at 4,000 and stood at 11.4 MB at the end, with no more handles or objects.
- The times depend on the computer and on what else it does. A time fails only when it is over its limit in three rounds. A start waits for a processor when others use them all: on the busy computer 40 starts took 476 to 2,664 ms, while the program itself worked 172 to 281 ms in each. So with less than half of the processor spare, the program's own processor time counts for the start. The count of drawn pixels in `tests/standard_tests.c` does not depend on the computer and catches a redraw of too much on any.
- The table was measured with a picture that the probe asked for at once. Since 2026-12-23 it waits until Windows lets the program draw by itself, as for a person, and an operator counts once its ring shows. That run gave 2.5 ms for a hover, 16.2 for a press, 5.7 for a digit and 5.6 for an operator, on a computer with no processor to spare.
- A window that does not show or answer within 15 seconds counts as stopped. A busy computer has held two separate windows at the same moments, for up to 2.7 seconds and once for more than 5, while neither did any work. That is no speed of Calculator, and the times above come from the middle sample.
- Larger text moves the keys and makes the window higher. The probe finds them there too, and a run at 200 percent text proves it.
- The limit for memory is the highest of the runs above plus a tenth, the one for size is the program plus a tenth.
- On a private desktop Windows takes the hover away before it is drawn. The hover time is therefore the time of the drawing, and the look of a hover is proved in `tests/standard_tests.c`.
- The page looks as it did. Next to c89eec8, 121 to 157 of its 153,920 pixels differ, all in and beside the column of operators, on the edges of its symbols, each by one step of 255, because the SDK now draws through a clip.

## Changing a limit

A limit is the operator's to raise. When a change makes the program slower or larger, find the cause first and write the new numbers here with their commit.
