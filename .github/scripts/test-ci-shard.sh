#!/usr/bin/env bash
# Tests ci-shard.sh. Run from anywhere: .github/scripts/test-ci-shard.sh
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

# Without weights the deal is every n-th test by position.
: > "$work/none"
ok "no weights: every n-th by position" same \
    "$("$here/ci-shard.sh" 2 3 "$work/names" "$work/none" | plain \
        | paste -sd' ' -)" 'a2 a4 a6 a8 big-100'

# The committed list: names and whole seconds, longest first.
weights="$here/../ci-test-weights.txt"
ok "the committed weights are well formed" same \
    "$(grep -v '^#' "$weights" | grep -cvE '^[a-z0-9_.@-]+ [0-9]+$' \
        || true)" 0
ok "the committed weights name each test once" same \
    "$(grep -v '^#' "$weights" | cut -d' ' -f1 | sort | uniq -d | wc -l)" 0

if [ "$failures" -ne 0 ]; then
    echo "$failures ci-shard.sh test(s) failed."
    exit 1
fi
echo "All ci-shard.sh tests passed."
