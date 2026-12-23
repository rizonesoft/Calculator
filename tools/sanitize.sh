#!/usr/bin/env bash
# Run the engine's tests on Linux with AddressSanitizer and UndefinedBehaviorSanitizer:
#   tools/sanitize.sh <Impossible SDK folder> [folder for the program]
# The engine's files come from CMakeLists.txt, so a new one is covered without an edit here.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
sdk="$(cd "${1:?the folder of Impossible SDK}" && pwd)"
out="${2:-$root/build/sanitize}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
cd "$root"
engine="$(sed -n '/^set(ENGINE /,/)/p' CMakeLists.txt | tr -d '\n' | sed 's/^set(ENGINE //; s/)$//')"
[ -n "$engine" ] || { echo "CMakeLists.txt has no set(ENGINE ...)" >&2; exit 1; }
python3 tests/keypad_fixture.py design/layout.json "$out/keypad_fixture.h"
python3 tests/guide_fixture.py docs/guide/standard.md "$out/guide_fixture.h"
# shellcheck disable=SC2086  # the list is one word for each file
"${CC:-cc}" -std=gnu23 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all \
    -Iengine -I"$sdk/include" -I"$out" -o "$out/engine-tests" tests/engine_tests.c tests/linux_host.c $engine -lpthread
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1 "$out/engine-tests"
