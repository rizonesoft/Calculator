## Plan self-check:

1. Independent localized spellings and measured widths catch hard-coded commas and first-fit selection.
2. Short buffers reject the whole result. No files are opened.
3. Round-trip compares the decimal shown. The underlying rational stays intact.
4. num_parse accepts only canonical decimal notation. prog_format emits spaced binary nibbles.
5. Verified engine headers, SDK build tool and CMake targets. display.c is new.
6. Existing numeric formats and history records stay unchanged.
7. Test invalid grouping, embedded NUL, UTF-8 boundaries, width and overflow.
8. The caller owns all writable state and no files are shared.
9. Explicit byte spans and integer measurements work across Windows and the portable engine.
10. No path or link handling is used.
11. Each item names the display source, a distinguishing check and a rejected substitute. The contract cites the engine formatters.
12. Preserve output on refusal and retry with valid dimensions or capacity.
13. The section states platform, interpreter, concurrency, filesystem and input assumptions.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-16T18:57:26Z
- Candidate: 6f037685b49ee2c3905702532ce29e6fb2b43800
- Effort: medium
- Lenses: plan
- Lines: 20
- Digest: f52fbde77f4b3112

1. **P1.** Concurrent parsing can race on shared allocator state. Path: Two supported callers paste decimal values simultaneously into distinct buffers. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:86,99` through `engine/num.c:332` to `engine/big.c:24-26,42-59`. Allocation and release modify unsynchronized global counters even with failure injection disabled. Require concurrency-safe allocation accounting at its owning layer and concurrent parse, format and release tests.

2. **P1.** Some displayed results cannot paste back equal. Path: A scientific calculation produces `1 / (3 × 10^1210)`. Its exact denominator fits the engine, but its displayed 32-significant-digit decimal requires a denominator exceeding the engine limit. Evidence: traced `engine/num.c:65-74,351-362,375-399` and `engine/num.h:10-13`. Ran `python3 -B -c 'print((3*10**1210).bit_length(),(10**1242).bit_length())'`, which returned `4022 4126` against the 4096-bit limit. Lines 90 and 99 must resolve this representability conflict and test the actual display-to-paste path at both numeric extremes.

3. **P1.** Paste refusal lacks an independent numeric correctness test. Path: A user pastes a localized decimal with malformed grouping, an invalid exponent or a programmer value outside the selected word range. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:88-90,99,102` and `engine/prog.h:43-55`. Round-trip equality alone permits complementary formatter and parser mistakes, and width preservation leaves out-of-range paste handling ambiguous. Specify accepted grammar and signed and unsigned bounds, test independently authored inputs against exact expected values, and require refusal without truncation, wrapping or mutation followed by successful recovery.

4. **P2.** The fitting checkpoint accepts an implementation that always reports shortening. Path: A user resizes the calculator or enters a result that fits at several available sizes. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:88,95,98,102` against `design/SPEC.md:11`. Require exact expected size and status for unsorted sizes, equality at the width boundary, one pixel below it, multiple fits, no fit and subsequent recovery. Require refusal tests for invalid size lists and measurements. A compiling implementation that always returns the smallest size or reports shortening must fail.

5. **P2.** No section guarantees access to every digit when nothing fits. Path: A long scientific result or 64-bit binary representation exceeds the smallest available display size. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:88,95,98,121-127,175-179` against `design/SPEC.md:11`. Preserving the original buffer and reporting shortening does not ensure users can inspect the entire result. Define the lossless fallback contract, assign its native interaction to §3 and §5, and test complete digit access and copying.

6. **P2.** Caret position is ambiguous around nondigit characters. Path: A user inserts or deletes immediately before or after a decimal mark, exponent marker or exponent sign. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:88,97`. Both sides of each marker have the same preceding digit count. Specify which side survives regrouping, how generated separators behave during deletion, and assert exact resulting text and UTF-8 byte offsets for each edit, including invalid offsets and multibyte separators.

7. **P2.** The required trailing zero can disappear before grouping. Path: The approved calculation `1,248 × 1.15` must display `1,435.20`. Evidence: traced `design/SPEC.md:60` through `engine/standard.c:64-67,357-359` to `engine/num.c:381-384`, which strips trailing zeros. Lines 88-90 and 97 need a display precision contract or an explicit assignment to §3 for retaining the required scale. Test the production calculation through formatting, grouping and paste, including preservation of the displayed zero.

8. **P2.** Allocation failure is absent from the refusal and recovery proof. Path: A paste or conversion runs out of memory while constructing a number or formatting its digits. Evidence: traced `todo/01-calculator/TODO-01-calculator-window.md:86-90,102`, `engine/num.c:332,365-380` and `engine/big.h:27-38`. Include allocation failure in the threat model and use the existing failure hooks to verify typed failure, unchanged caller-owned results, released allocations and successful retry independently of insufficient output capacity.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention
