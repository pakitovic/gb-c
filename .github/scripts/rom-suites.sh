#!/usr/bin/env bash
# Runs the ROM suites of a configured and built tree and prints their
# count, ROM by ROM (tests/roms/suites.cmake; cmake/GbRomSuite.cmake).
#
#   rom-suites.sh <build directory>
#
# The table goes to standard output and, in a GitHub job, to its summary.
# Exit status: 0 when every ROM gave the result noted for it, 1 when one
# did not (rom-suites-table.py says which), 2 on a usage or tool error.
set -u
if [ $# -ne 1 ] || [ ! -f "$1/CMakeCache.txt" ]; then
    echo "usage: $0 <configured build directory>" >&2
    exit 2
fi
build=$1
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

ctest --test-dir "$build" -L '^suite-' --show-only=json-v1 \
    > "$work/inventory.json" || exit 2
# ctest's own status is not used: the table decides, from each test's
# result, and a failed test's output is shown here for the log.
ctest --test-dir "$build" -L '^suite-' -j "$(nproc 2>/dev/null || echo 2)" \
    --output-on-failure --output-junit "$work/junit.xml" > "$work/ctest.log"
tail -n 40 "$work/ctest.log" >&2
[ -f "$work/junit.xml" ] || exit 2

python3 -I "$here/rom-suites-table.py" "$work/inventory.json" \
    "$work/junit.xml" "$build/rom-suites-tests.txt" \
    "$build/rom-suites-absent.txt" > "$work/table.md"
status=$?
cat "$work/table.md"
if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
    cat "$work/table.md" >> "$GITHUB_STEP_SUMMARY"
fi
# A skipped ROM (an asset that could not be fetched) is not a failure
# (AGENTS.md, rule 10), but the count is then not the suite's: say so.
skipped=$(awk -F'|' 'NR > 4 && NF > 10 { n += $(NF - 2) } END { print n + 0 }' \
    "$work/table.md")
if [ "$skipped" -gt 0 ]; then
    echo "::warning::$skipped ROMs of the suites were skipped: an asset could not be fetched"
fi
[ "$status" -le 1 ] || status=2
exit "$status"
