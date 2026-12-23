#!/bin/sh
# Runs every test and prints a summary. (make test)
cd "$(dirname "$0")/.." || exit 1
fail=0
./build/test_ds || fail=1
./build/test_engine || fail=1
./build/test_real >/dev/null 2>&1 && echo "real files + real audio: ok" || { echo "real files + real audio: not working yet"; fail=1; }
for s in tests/scripts/*.keys; do
    n=$(basename "$s" .keys)
    ./build/nava --demo --seed 1 --tracks 2000 --cols 110 --rows 34 --script "$s" > "build/$n.out" 2>/dev/null
    if diff -u "tests/golden/$n.txt" "build/$n.out" > "build/$n.diff" 2>&1; then echo "screen '$n' matches the reference: ok"
    else echo "screen '$n' matches the reference: not yet (diff in build/$n.diff)"; fail=1; fi
done
exit $fail
