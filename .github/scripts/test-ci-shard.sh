#!/usr/bin/env bash
# Tests ci-shard.sh and ci-test-costs.sh. Run from anywhere:
# .github/scripts/test-ci-shard.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

ok() { # name condition...
    local name=$1
    shift
    if "$@"; then
        echo "ok   $name"
    else
        echo "FAIL $name"
        failures=$((failures + 1))
    fi
}
same() { [ "$1" = "$2" ]; }

# Twelve light tests, four heavy ones and two canaries, in CTest's order.
cat > "$work/names" <<'LIST'
test_build_mode
a1
a2
big-900
a3
a4
big-500
a5
a6
selftest_asan_canary
a7
big-400
a8
a9
a10
big-100
a11
a12
LIST
cat > "$work/weights" <<'LIST'
# name seconds
big-100 100
big-400 400
big-500 500
big-900 900
gone-from-the-lists 5000
LIST

shards() { # count: writes $work/out-<k> for every shard
    local k
    for k in $(seq "$1"); do
        "$here/ci-shard.sh" "$k" "$1" "$work/names" "$work/weights" \
            > "$work/out-$k"
    done
}
canaries='selftest_asan_canary test_build_mode'
plain() { grep -vxE 'test_build_mode|selftest_asan_canary' "$@"; }

for n in 1 2 3 4; do
    shards "$n"
    files=$(for k in $(seq "$n"); do echo "$work/out-$k"; done)
    # shellcheck disable=SC2086
    ok "$n shards run every test once" same \
        "$(plain -h $files | sort | paste -sd' ' -)" \
        "$(plain "$work/names" | sort | paste -sd' ' -)"
    for k in $(seq "$n"); do
        ok "shard $k of $n has the canaries" same \
            "$(grep -xE 'test_build_mode|selftest_asan_canary' \
                "$work/out-$k" | sort | paste -sd' ' -)" "$canaries"
    done
done

# Each goes to the shard with the fewest seconds so far, the first on a
# tie: 900 + 100 | 500 + 400, not 900 + 500 | 400 + 100 as taking every
# second would give.
shards 2
ok "the long tests are dealt by seconds" same \
    "$(grep -h '^big-' "$work/out-1" | sort | paste -sd' ' -)" \
    'big-100 big-900'
ok "the other shard takes the rest" same \
    "$(grep -h '^big-' "$work/out-2" | sort | paste -sd' ' -)" \
    'big-400 big-500'
ok "the light tests are split evenly" same \
    "$(grep -c '^a' "$work/out-1") $(grep -c '^a' "$work/out-2")" '6 6'
ok "a weight for a test not selected is ignored" same \
    "$(cat "$work"/out-* | grep -c gone || true)" 0

# The light tests are not dealt in CTest's order, where the lists repeat
# with a period: forty ROMs on three models each, the third the slow one.
# Every third by position would give one shard all forty.
: > "$work/none"
for rom in $(seq 40); do
    printf 'rom%d@a\nrom%d@b\nrom%d@slow\n' "$rom" "$rom" "$rom"
done > "$work/periodic"
slow() { # shard shards: how many of the slow ones the shard runs
    "$here/ci-shard.sh" "$1" "$2" "$work/periodic" "$work/none" \
        | grep -c '@slow$' || true
}
for n in 3 4; do
    worst=0
    for k in $(seq "$n"); do
        got=$(slow "$k" "$n")
        [ "$got" -le "$worst" ] || worst=$got
        ok "$n shards, periodic list: shard $k has 30 or 40 tests" same \
            "$("$here/ci-shard.sh" "$k" "$n" "$work/periodic" "$work/none" \
                | wc -l | tr -d ' ')" "$((120 / n))"
    done
    ok "$n shards, periodic list: no shard takes half the slow ones" \
        test "$worst" -lt 20
done
ok "the deal of a list does not depend on its order" same \
    "$("$here/ci-shard.sh" 2 3 "$work/periodic" "$work/none" | sort \
        | paste -sd' ' -)" \
    "$(sort -r "$work/periodic" > "$work/reversed"
        "$here/ci-shard.sh" 2 3 "$work/reversed" "$work/none" | sort \
            | paste -sd' ' -)"

# The shards of a target each work out the whole deal and keep their own
# share, so they must all read the same list: a shard that fell back to
# the default would run some tests twice and others never, every job
# green. The jobs named "<target>, shard k/n" agree on test_weights.
ok "the shards of each target deal by the same weights" same \
    "$(jq -r '[.[] | select(.shards)
        | {t: (.name | sub(", shard [0-9]+/[0-9]+$"; "")),
           w: (.test_weights // "")}]
        | group_by(.t) | map(select(([.[].w] | unique | length) > 1))
        | .[][0].t' "$here/../ci-matrix.json")" ""

# The committed lists: names and whole seconds, longest first. The default
# one, the SameBoy comparisons' (ci.yml names it) and each one a job of
# .github/ci-matrix.json names in test_weights, which must exist: a path
# that names no file would stop that job's deal, and a malformed line
# would deal its test as a light one.
for weights in "$here/../ci-test-weights.txt" \
    "$here/../ci-sameboy-weights.txt" $(jq -r \
    '[.[] | .test_weights // empty] | unique | .[]' \
    "$here/../ci-matrix.json" | sed "s|^\.github/|$here/../|"); do
    list=${weights##*/}
    ok "$list exists" test -f "$weights"
    [ -f "$weights" ] || continue
    ok "$list is well formed" same \
        "$(grep -v '^#' "$weights" | grep -cvE '^[A-Za-z0-9_.@+-]+ [0-9]+$' \
            || true)" 0
    ok "$list names each test once" same \
        "$(grep -v '^#' "$weights" | cut -d' ' -f1 | sort | uniq -d \
            | wc -l | tr -d ' ')" 0
    ok "$list is sorted by weight" same \
        "$(grep -v '^#' "$weights" | cut -d' ' -f2 | sort -rn \
            | paste -sd' ' -)" \
        "$(grep -v '^#' "$weights" | cut -d' ' -f2 | paste -sd' ' -)"
done

# CTest starts first what ci-test-costs.sh says is longest, whatever the
# order of registration, and the rest in that order. The names are those
# of a real ctest run over tests that do nothing.
build="$work/build"
mkdir "$build"
for name in light-1 big-100 light-2 big-900 big-400 light-3; do
    echo "add_test($name \"$(command -v true)\")"
done > "$build/CTestTestfile.cmake"
order() {
    (cd "$build" && ctest -j 2 2>&1) \
        | sed -nE 's/^ *Start +[0-9]+: (.*)$/\1/p' | paste -sd' ' -
}
ok "without costs CTest keeps the registered order" same "$(order)" \
    "light-1 big-100 light-2 big-900 big-400 light-3"
rm -r "$build/Testing"
"$here/ci-test-costs.sh" "$build" "$work/weights"
ok "with them the longest start first" same "$(order)" \
    "big-900 big-400 big-100 light-1 light-2 light-3"

if [ "$failures" -ne 0 ]; then
    echo "$failures ci-shard.sh test(s) failed."
    exit 1
fi
echo "All ci-shard.sh tests passed."
