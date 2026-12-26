#!/usr/bin/env bash
# Tests ci-tier.sh, ci-matrix.sh and the tiers of ci-matrix.json. Run from anywhere:
# .github/scripts/test-ci-tier.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# check <name> <expected tier> <event> <labels> <file>...
#       (the single file "-" means "could not list")
check() {
    local name=$1 tier=$2 event=$3 labels=$4
    shift 4
    local files="$work/files" got
    if [ "${1:-}" = - ]; then
        files=
    else
        printf '%s\n' "$@" > "$files"
        [ $# -gt 0 ] || : > "$files"
    fi
    got=$("$here/ci-tier.sh" "$event" "$labels" "$files")
    if [ "$got" = "tier=$tier" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name: $got"
        failures=$((failures + 1))
    fi
}

# The full tier is the nightly run's and a manual run's; a push to main
# runs the fast one (maintainer's decision, 2026-12-21).
check "a push to main runs the fast tier" fast push '[]' -
check "the nightly run runs everything" full schedule '[]' -
check "a manual run runs everything" full workflow_dispatch '[]' -
check "core code is fast" fast pull_request '[]' \
    src/core/ppu.c docs/research/phase-12.md
check "a test list is fast" fast pull_request '[]' \
    tests/roms/pending.txt
check "a CMake test list is fast" fast pull_request '[]' \
    src/core/ppu.c tests/roms/mooneye.cmake
check "documentation only" docs pull_request '[]' \
    docs/research/phase-12.md README.md AGENTS.md LICENSE
# The build reads the active phase from cmake/GbActivePhase.cmake, so
# every Markdown file, the roadmap included, is documentation.
check "the roadmap is documentation" docs pull_request '[]' \
    docs/ROADMAP.md
check "the roadmap beside other documentation" docs pull_request \
    '[]' docs/ROADMAP.md docs/research/phase-15.md AGENTS.md
check "Markdown anywhere is documentation" docs pull_request '[]' \
    tests/roms/README.md .github/notes.md
# No file sends a pull request to the full tier on its own: its author
# adds the label full-ci when the change has a reason to need it.
check "the active phase is fast" fast pull_request \
    '[]' cmake/GbActivePhase.cmake docs/ROADMAP.md
check "the root CMakeLists.txt is fast" fast pull_request '[]' \
    src/core/ppu.c CMakeLists.txt
check "the presets are fast" fast pull_request '[]' CMakePresets.json
check "a CMake module is fast" fast pull_request '[]' cmake/Assets.cmake
check "the workflow and its scripts are fast" fast pull_request '[]' \
    .github/ci-matrix.json
check "tools are fast" fast pull_request '[]' \
    tools/sameboy-compare/main.c
check "the label full-ci" full pull_request '["full-ci"]' \
    src/core/ppu.c
check "full-ci beside another label" full pull_request \
    '["bug", "full-ci"]' src/core/ppu.c
check "full-ci on documentation" full pull_request '["full-ci"]' \
    README.md
check "another label changes nothing" fast pull_request '["bug"]' \
    src/core/ppu.c
check "files not listed: fast, never documentation" fast pull_request \
    '[]' -
check "no files at all is not documentation" fast pull_request '[]'
# One file that is not documentation, after the first, is enough to make
# a pull request of thousands of files fast.
many=()
for i in $(seq 1 20000); do many+=("src/core/file$i.c"); done
check "a long list with code is fast" fast pull_request '[]' \
    README.md "${many[@]}"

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
expect "the fast tier leaves macOS, s390x and ARM to the nightly run" \
    '[.[] | select(.tiers | index("fast")) | .name]
     | all(.[]; (contains("macOS") or contains("s390x")
                 or contains("ARM")) | not)'
expect "shards of a target are complete" \
    '[.[] | select(.shards)] | group_by(.name | sub(", shard.*"; ""))
     | all(.[]; (map(.shard) | sort) == [range(1; .[0].shards + 1)]
                and (map(.tiers) | unique | length) == 1)'
expect "the shards of a target agree on their number" \
    '[.[] | select(.shards)] | group_by(.name | sub(", shard.*"; ""))
     | all(.[]; (map(.shards) | unique | length) == 1)'
expect "every per-preset Linux job builds the player" \
    'all(.[] | select(.name | contains(", preset ")); .sdl3 == true)'
expect "the comparisons' shares are complete in the full tier" \
    '[.[] | select(.sameboy_shard and (.tiers | index("full")))]
     | (map(.sameboy_shards) | unique) as $n
     | ($n | length) == 1
       and (map(.sameboy_shard) | sort) == [range(1; $n[0] + 1)]
       and all(.[]; .sameboy_preset == "asan-ubsan")'
expect "the comparisons' shares are complete in the fast tier" \
    '[.[] | select(.sameboy_shard and (.tiers | index("fast")))]
     | (map(.sameboy_shards) | unique) as $n
     | ($n | length) == 1
       and (map(.sameboy_shard) | sort) == [range(1; $n[0] + 1)]
       and all(.[]; .sameboy_preset == "release"
                    and .require_sameboy == true)'
expect "a job that narrows its tests runs only in the fast tier" \
    'all(.[] | select(.tests or .more_tests); .tiers == ["fast"])'
expect "a job runs the preset it keeps its ROM tests in" \
    'all(.[] | select(.rom_preset);
         .rom_preset as $rom | .presets | split(" ") | index($rom) != null)'
expect "a full cross job keeps its ROM tests in its sanitizer preset" \
    '[.[] | select(.cross and (.tiers | index("full")))]
     | length > 0 and all(.[]; .rom_preset // "" | endswith("ubsan"))'
expect "a job with a second ctest call narrows its first" \
    'all(.[] | select(.more_tests); .tests)'
expect "no native full job tests the sanitizers and the plain presets at once" \
    'all(.[] | select((.tiers | index("full")) and (.cross | not));
         (.presets | split(" ")) as $p
         | all($p[]; startswith("asan") | not) or ($p | length) == 1)'
expect "the full MSVC jobs test each preset once, ASan with them" \
    '[.[] | select((.tiers | index("full")) and .cc == "cl")
      | (.presets | split(" ")) - ((.build_only // "") | split(" ")) | .[]]
     | sort == ["asan", "dev", "dev-c11", "release"]'
# The first job to finish saves the cache; one without a build the others
# need would be hit, never saved again, and SDL built on every run.
expect "jobs that share an SDL cache build the same types" \
    '[.[] | select(.sdl3)] | group_by([.os, .cc, .shell, .sdl3_cache])
     | all(.[]; map(.presets | split(" ")
                    | map(startswith("release")) | unique)
                | unique | length == 1)'
# The nightly run compares with SameBoy in every preset, which ran a job of
# three presets past its 90 minutes (ci.yml, header).
expect "a native Linux job of the full tier tests one preset" \
    'all(.[] | select((.tiers | index("full")) and .os == "ubuntu-24.04"
                      and (.cross | not));
         (.presets | split(" ")) - ((.build_only // "") | split(" "))
         | length == 1)'
# dev-c11 is the same language as dev (AGENTS.md, rule 1), so in the full
# tier it is built beside dev and runs no tests, as in the fast tier
# (maintainer's decision, 2026-12-19).
expect "both Linux compilers test dev and release in the full tier" \
    '[.[] | select((.tiers | index("full")) and .os == "ubuntu-24.04"
                   and (.cross | not))
      | {cc, tested: ((.presets | split(" "))
                      - ((.build_only // "") | split(" ")))}] as $j
     | all(("gcc", "clang") as $cc | ("dev", "release") as $p
           | [$cc, $p];
           . as [$cc, $p] | any($j[]; .cc == $cc and .tested == [$p]))'
expect "both Linux compilers build dev-c11 without testing it" \
    '[.[] | select((.tiers | index("full")) and .os == "ubuntu-24.04"
                   and (.cross | not))] as $j
     | all("gcc", "clang"; . as $cc
           | any($j[]; .cc == $cc
                       and ((.build_only // "") | split(" ")
                            | index("dev-c11"))))
       and all($j[]; ((.presets | split(" ")) | index("dev-c11")) as $i
                     | $i == null or ((.build_only // "") | split(" ")
                                      | index("dev-c11")) != null)'
# The jobs of a compiler share an SDL cache, which the first to finish
# saves: one that builds no Debug SDL must not save it for the others.
expect "a Linux job that builds only Release SDL has a cache of its own" \
    'all(.[] | select(.sdl3 and .os == "ubuntu-24.04");
         ((.presets | split(" ")) - ["release", "release-no-hacks"]
          | length == 0) == (.sdl3_cache == "release"))'
# macOS has no push or pull request to repeat a cut night, and four presets
# of every test no longer fitted in the nightly run's limit (ci.yml,
# "macOS runs apart").
expect "each macOS job tests one preset, release or asan-ubsan" \
    '[.[] | select(.name | startswith("macOS"))
      | (.presets | split(" ")) - ((.build_only // "") | split(" "))]
     | sort == [["asan-ubsan"], ["release"]]'
expect "macOS builds dev and dev-c11 without testing them" \
    '[.[] | select(.name | startswith("macOS")) | .build_only // ""
      | split(" ")[]] | sort == ["dev", "dev-c11"]'
expect "macOS compares with SameBoy in release only, at night too" \
    '[.[] | select(.name | startswith("macOS"))]
     | all(.[]; .sameboy_nightly == "preset")
       and ([.[] | select(.sameboy_preset)]
            | length == 1 and .[0].sameboy_preset == "release"
              and .[0].require_sameboy == true
              and (.[0].presets | split(" ") | index("release") != null))'
expect "a manual macOS run has the nightly run's 120 minutes" \
    'all(.[] | select(.name | startswith("macOS")); .timeout_minutes == 120)'
expect "a macOS job that builds no Release SDL has a cache of its own" \
    'all(.[] | select(.name | startswith("macOS"));
         ((.presets | split(" ") | index("release")) == null)
         == (.sdl3_cache == "debug"))'
expect "a build-only preset is one of the job's presets" \
    'all(.[] | select(.build_only);
         (.build_only | split(" ")) - (.presets | split(" ")) | length == 0)'

# The jobs of a run (ci-matrix.sh): the run named CI takes every job of
# its tier but macOS's, and CI macOS takes the macOS jobs alone.
jobs() { "$here/ci-matrix.sh" "$@" 2> /dev/null; }
judge() { # name jq-filter tier target
    if jobs "$3" "$4" | jq -e "$2" > /dev/null; then
        echo "ok   $1"
    else
        echo "FAIL $1"
        failures=$((failures + 1))
    fi
}
macos='map(select(.name | startswith("macOS"))) | length'
full=$(jq '[.[] | select(.tiers | index("full"))] | length' "$matrix")
judge "CI, full tier: every job but the macOS ones" \
    "($macos) == 0 and length == $full - 2" full ""
judge "CI macOS, full tier: the macOS jobs alone" \
    "($macos) == 2 and length == 2" full macos
judge "CI, fast tier: jobs, none of them macOS" \
    "($macos) == 0 and length > 5" fast ""
judge "CI macOS, fast tier: no job" 'length == 0' fast macos
judge "the docs tier has no job" 'length == 0' docs ""
judge "the docs tier has no macOS job" 'length == 0' docs macos
judge "a job goes to the matrix without its tiers" \
    'all(.[]; has("tiers") | not)' full ""
if jobs full linux > /dev/null; then
    echo "FAIL an unknown target is an error"
    failures=$((failures + 1))
else
    echo "ok   an unknown target is an error"
fi

[ "$failures" -eq 0 ] || exit 1
echo "All ci-tier.sh tests passed."
