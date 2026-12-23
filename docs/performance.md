# Speed and resources

Calculator answers a hover in about 1 ms and a clicked digit in about 5 ms at 150 percent. The build of 2026-12-22 16:06 needed over 200 ms for each. `app.json` holds the limits, and `app_build.py` of the SDK measures the real program against them after the tests, so a slow or wasteful build stops there.

## Measure it

```
python ../SDK/tools/program_limits.py build/windows/Calculator.exe
```

In WSL the command is `python3` and the folder `build/linux`. It prints each number with its limit. `docs/app-json.md` of the SDK says what each one is. That tool never carries out a button, so `tests/test_limits.py` times what a person waits for: the digit in the readout and the ring around an operator. An operator counts once the running sum is right too. It also does 1,000 real actions, five for each sum, and looks for what they leave behind. Its limits are in `tests/limits.json`.

## Before and after

Measured on 2026-12-23 in turn with the same probe, Calculator's own as it was at b53d487 (`tests/limits_probe.py`): Windows 11, Intel Core i5-11600K, 144 DPI (150 percent), a Standard window on a private desktop, every processor of the computer in use. A time runs until Windows has let the program draw and the right pixels were read. Times are the middle of three rounds, each the median of 27 inputs or of five starts.

| | Before | The SDK's cheaper corners alone | Now | Limit that day |
| --- | --- | --- | --- | --- |
| Calculator commit | a00befb | c89eec8 | b73f052 | |
| SDK commit | 73a19242 | 5d562437 | 5d562437 | |
| Hover to picture | 211.0 ms | 31.5 ms | 1.1 ms | 50 ms |
| Press to picture | 248.3 ms | 45.7 ms | 14.8 ms | 50 ms |
| Digit to picture | 211.4 ms | 34.5 ms | 5.1 ms | 50 ms |
| Operator to picture | 214.2 ms | 34.5 ms | 5.0 ms | 50 ms |
| Whole redraw | 198.3 ms | 30.1 ms | 12.8 ms | none |
| Start to first keys | 406.2 ms | 156.2 ms | 171.9 ms | 500 ms |
| Processor time in 10 idle seconds | 0 ms | 0 ms | 0 ms | 0 ms |
| Private memory after 1,000 actions | 8,454,144 | 8,400,896 | 9,416,704 | 10,412,441 |
| Memory growth, 100 to 1,000 actions | 1,036,288 | 823,296 | 897,024 | 1,048,576 |
| Growth of handles | none | none | none | 0 |
| Growth of GDI and USER objects | none | none | none | 0 |
| Program size in bytes | 3,441,152 | 3,444,224 | 3,449,344 | 3,793,715 |

The kept background costs about 1 MB of memory. That is the price of the faster redraw.

## What the numbers do not say

- The growth in memory is not a leak: a run of 10,000 actions rose to 11.2 MB at 4,000 and stood at 11.4 MB at the end, with no more handles or objects.
- The times depend on the computer and on what else it does. A time fails only when it is over its limit in three rounds. A start waits for a processor when others use them all: on the busy computer 40 starts took 476 to 2,664 ms, while the program itself worked 172 to 281 ms in each. The shared tool starts the program up to twelve times and takes the fastest, and where a thread that is ready waits too long for a processor it gives no number and stops the build. The count of drawn pixels in `tests/standard_tests.c` does not depend on the computer and catches a redraw of too much on any.
- a00befb needs longer than the two minutes that a probe may take for 1,000 actions, so its idle time, memory and objects come from an earlier run without that limit. The whole redraw is from that run in all three columns: there the probe asked for the picture itself, 21 times.
- A program that stands in a folder of WSL reaches Windows over a network share, and each start reads it anew. On 2026-12-23, with 18 threads waiting for 6 processors, the first picture took 92 and 196 ms from drive C and 788 and 1,057 ms from the share. That is no speed of Calculator either. Until the SDK's tool starts such a program from a disk, prove a change from a folder on a drive of Windows.
- The starts of the table are the program's own processor time, because less than half of the processor was spare that day. The clock alone counts now.
- A window that does not show or answer within 15 seconds counts as stopped. A busy computer has held two separate windows at the same moments, for up to 2.7 seconds and once for more than 5, while neither did any work. That is no speed of Calculator, and the times above come from the middle sample.
- Larger text moves the keys and makes the window higher. The probe finds them there too, and a run at 200 percent text proves it.
- The shared limits measure memory after the first picture and count growth only when it goes on for 7,200 actions, so their numbers for memory are not those of the table.
- On a private desktop Windows takes the hover away before it is drawn. The hover time is therefore the time of the drawing, and the look of a hover is proved in `tests/standard_tests.c`.
- The page looks as it did. Next to c89eec8, 121 to 157 of its 153,920 pixels differ, all in and beside the column of operators, on the edges of its symbols, each by one step of 255, because the SDK now draws through a clip.

## Changing a limit

A limit is the operator's to raise. When a change makes the program slower or larger, find the cause first and write the new numbers here with their commit.

`file_kb` is 3706, the 3369 KB of the day the limit was set (0c3ea52) plus a tenth. The program has 3372 KB since, and the limit was not raised with it. `private_kb` is 9452, the highest of the runs at 150 percent, 8592 KB, plus a tenth.
