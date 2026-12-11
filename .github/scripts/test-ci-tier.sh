#!/usr/bin/env bash
# Tests ci-tier.sh and the tiers of ci-matrix.json. Run from anywhere:
# .github/scripts/test-ci-tier.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# check <name> <expected tier> <expected platform> <event> <action> <label>
#       <labels> <file>...   (the single file "-" means "could not list")
check() {
    local name=$1 tier=$2 platform=$3 event=$4 action=$5 label=$6 labels=$7
    shift 7
    local files="$work/files" got
    if [ "${1:-}" = - ]; then
        files=
    else
        printf '%s\n' "$@" > "$files"
        [ $# -gt 0 ] || : > "$files"
    fi
    got=$("$here/ci-tier.sh" "$event" "$action" "$label" "$labels" "$files" \
        | paste -sd' ' -)
    if [ "$got" = "tier=$tier platform_sensitive=$platform" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name: $got"
        failures=$((failures + 1))
    fi
}

check "a push runs everything" full true push "" "" '[]' -
check "the nightly run runs everything" full true schedule "" "" '[]' -
check "core code is fast" fast false pull_request opened "" '[]' \
    src/core/ppu.c docs/research/phase-12.md
check "a test list is fast" fast false pull_request synchronize "" '[]' \
    tests/roms/pending.txt
check "documentation only" docs false pull_request opened "" '[]' \
    docs/research/phase-12.md README.md AGENTS.md LICENSE
check "the roadmap is read by the build" fast false pull_request opened "" \
    '[]' docs/ROADMAP.md
check "CMake is platform-sensitive" full true pull_request opened "" '[]' \
    src/core/ppu.c tests/roms/mooneye.cmake
check "a CMakeLists.txt anywhere" full true pull_request opened "" '[]' \
    tests/CMakeLists.txt
check "the workflow and its scripts" full true pull_request opened "" '[]' \
    .github/ci-matrix.json
check "tools build third-party code" full true pull_request opened "" '[]' \
    tools/sameboy-compare/main.c
check "a renamed file's old name counts" full true pull_request opened "" \
    '[]' docs/notes.md cmake/Old.cmake
check "the label full-ci" full false pull_request synchronize "" \
    '["full-ci"]' src/core/ppu.c
check "adding full-ci" full false pull_request labeled full-ci \
    '["full-ci"]' src/core/ppu.c
check "full-ci on documentation" full false pull_request labeled full-ci \
    '["full-ci"]' README.md
check "another label starts nothing" skip false pull_request labeled bug \
    '["bug"]' src/core/ppu.c
check "another label beside full-ci" skip false pull_request labeled bug \
    '["bug", "full-ci"]' src/core/ppu.c
check "files not listed: when in doubt, full" full true pull_request opened \
    "" '[]' -
check "no files at all is not documentation" fast false pull_request opened \
    "" '[]'

# The matrix: every job names its tiers, the full tier keeps every target
# of the roadmap's table, and the fast one keeps the machine models that
# have caught faults on their own.
matrix="$here/../ci-matrix.json"
expect() { # name jq-filter
    if jq -e "$2" "$matrix" > /dev/null; then
        echo "ok   $1"
    else
        echo "FAIL $1"
        failures=$((failures + 1))
    fi
}
expect "every job has a name, tiers and presets" \
    'all(.[]; (.name | length > 0) and (.presets | length > 0)
        and (.tiers | length > 0)
        and (.tiers - ["fast", "full"] | length == 0))'
expect "job names are unique" '(map(.name) | unique | length) == length'
expect "the full tier has every target" \
    '[.[] | select(.tiers | index("full")) | .name] as $n
     | all(("Linux x86-64 GCC", "Linux x86-64 Clang", "macOS", "s390x",
            "PowerPC", "ARM 32-bit", "MSVC", "MinGW", "no hacks");
           . as $t | any($n[]; contains($t)))'
expect "the fast tier has Linux, PowerPC, Windows and no hacks" \
    '[.[] | select(.tiers | index("fast")) | .name] as $n
     | all(("Linux x86-64 GCC", "Linux x86-64 Clang", "PowerPC", "MSVC",
            "MinGW", "no hacks", "SameBoy");
           . as $t | any($n[]; contains($t)))'
expect "the fast tier leaves macOS, s390x and ARM to main" \
    '[.[] | select(.tiers | index("fast")) | .name]
     | all(.[]; (contains("macOS") or contains("s390x")
                 or contains("ARM")) | not)'
expect "shards of a target are complete" \
    '[.[] | select(.shards)] | group_by(.name | sub(", shard.*"; ""))
     | all(.[]; (map(.shard) | sort) == [range(1; .[0].shards + 1)]
                and (map(.tiers) | unique | length) == 1)'
expect "a build-only preset is one of the job's presets" \
    'all(.[] | select(.build_only);
         (.build_only | split(" ")) - (.presets | split(" ")) | length == 0)'

[ "$failures" -eq 0 ] || exit 1
echo "All ci-tier.sh tests passed."
