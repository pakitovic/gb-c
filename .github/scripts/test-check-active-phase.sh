#!/usr/bin/env bash
# Tests check-active-phase.sh on scratch roadmaps and CMake files. Run from
# anywhere: .github/scripts/test-check-active-phase.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# check <name> <expected: ok|fail> <phase in CMake> <roadmap line>...
check() {
    local name=$1 expected=$2 phase=$3 got
    shift 3
    printf '%s\n' "$@" > "$work/ROADMAP.md"
    printf '# A comment.\nset(GB_ACTIVE_PHASE %s)\n' "$phase" \
        > "$work/GbActivePhase.cmake"
    if "$here/check-active-phase.sh" "$work/ROADMAP.md" \
        "$work/GbActivePhase.cmake" > /dev/null 2>&1; then
        got=ok
    else
        got=fail
    fi
    if [ "$got" = "$expected" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name: $got"
        failures=$((failures + 1))
    fi
}

check "the phase in progress is the active one" ok 15 \
    '## Phase 14 — Game Link `[x]`' '## Phase 15 — CGB `[~]`' \
    '- **Phase 16 — AGB:** later.'
check "another phase in progress" fail 14 \
    '## Phase 14 — Game Link `[x]`' '## Phase 15 — CGB `[~]`'
check "no phase in progress" fail 15 \
    '## Phase 14 — Game Link `[x]`' '## Phase 15 — CGB `[x]`'
check "two phases in progress" fail 15 \
    '## Phase 15 — CGB `[~]`' '## Phase 16 — AGB `[~]`'
check "a number that only starts the same" fail 1 \
    '## Phase 15 — CGB `[~]`'
check "the legend's [~] is not a phase" ok 15 \
    'States: `[ ]` pending · `[~]` in progress · `[x]` closed' \
    '## Phase 15 — CGB `[~]`'
check "no number in the CMake file" fail '' \
    '## Phase 15 — CGB `[~]`'

# The repository's own files agree.
if "$here/check-active-phase.sh" > /dev/null; then
    echo "ok   the repository's roadmap and CMake file agree"
else
    echo "FAIL the repository's roadmap and CMake file agree"
    failures=$((failures + 1))
fi

[ "$failures" -eq 0 ] || exit 1
echo "All check-active-phase.sh tests passed."
