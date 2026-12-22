#!/usr/bin/env bash
# Tests ci-tested-tree.sh with a fake gh. Run from anywhere:
# .github/scripts/test-ci-tested-tree.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# The fake gh prints, as the --jq result, what the FAKE_* variable of the
# path it is asked for holds: the count of open "CI: main is red" issues,
# the merged pull request's head, the green runs of that head, the Tier
# job of a run (FAKE_JOB_<run>) and that job's "Tested tree" notes
# (FAKE_NOTES_<job>, one a line). It fails on a path that contains
# FAKE_FAIL, and logs every path it is asked for.
cat > "$work/gh" <<'EOF'
#!/usr/bin/env bash
path=$2
printf '%s\n' "$path" >> "$FAKE_LOG"
if [ -n "${FAKE_FAIL:-}" ] && [[ $path == *"$FAKE_FAIL"* ]]; then
    exit 1
fi
case "$path" in
*/issues\?*) printf '%s\n' "$FAKE_ISSUES" ;;
*/commits/*/pulls) printf '%s\n' "$FAKE_HEAD" ;;
*/actions/workflows/ci.yml/runs\?*) printf '%s\n' "$FAKE_RUNS" ;;
*/actions/runs/*/jobs\?*)
    run=${path#*/actions/runs/}
    var=FAKE_JOB_${run%%/*}
    printf '%s\n' "${!var:-}"
    ;;
*/check-runs/*/annotations\?*)
    job=${path#*/check-runs/}
    var=FAKE_NOTES_${job%%/*}
    printf '%s\n' "${!var:-}"
    ;;
*) exit 1 ;;
esac
EOF
chmod +x "$work/gh"

# check <name> <expected tested> [VAR=value...]: runs check on commit abc
# with tree t1. By default the issue is closed, pull request head h1 has
# green run 11, whose Tier job 21 recorded tree t1 in the fast tier.
check() {
    local name=$1 want=$2 got
    shift 2
    : > "$work/log"
    got=$(env GH="$work/gh" GITHUB_REPOSITORY=o/r FAKE_LOG="$work/log" \
        FAKE_ISSUES=0 FAKE_HEAD=h1 FAKE_RUNS=11 FAKE_JOB_11=21 \
        FAKE_NOTES_21="tree=t1 tier=fast" "$@" \
        "$here/ci-tested-tree.sh" check abc t1 2> /dev/null)
    if [ "$got" = "tested=$want" ]; then
        echo "ok   $name"
    else
        echo "FAIL $name: $got"
        failures=$((failures + 1))
    fi
}

check "a green fast run tested the same tree: skipped" true
check "a green full run tested the same tree: skipped" true \
    FAKE_NOTES_21="tree=t1 tier=full"
check "main moved after the run (another tree): runs" false \
    FAKE_NOTES_21="tree=t0 tier=fast"
check "a tree that only starts like this one: runs" false \
    FAKE_NOTES_21="tree=t10 tier=fast"
check "the run was of the docs tier: runs" false \
    FAKE_NOTES_21="tree=t1 tier=docs"
check "the run recorded no tree: runs" false FAKE_NOTES_21=
check "the run has no Tier job: runs" false FAKE_JOB_11=
check "no green run of the pull request: runs" false FAKE_RUNS=
check "an older run tested this tree, the newer another: skipped" true \
    FAKE_RUNS="12
11" FAKE_JOB_12=22 FAKE_NOTES_22="tree=t0 tier=fast"
check "a run with two notes, the second this tree: skipped" true \
    FAKE_NOTES_21="tree=t0 tier=fast
tree=t1 tier=fast"
check "no pull request merged the commit: runs" false FAKE_HEAD=
check "the issue CI: main is red is open: runs" false FAKE_ISSUES=1
check "the issues cannot be read: runs" false FAKE_FAIL=/issues
check "the pull request cannot be read: runs" false FAKE_FAIL=/pulls
check "the runs cannot be read: runs" false FAKE_FAIL=/workflows/
check "the jobs cannot be read: runs" false FAKE_FAIL=/jobs
check "the annotations cannot be read: runs" false FAKE_FAIL=/annotations

# The paths it asks for: green pull request runs of ci.yml at the head.
check "asks for the paths" true
want="repos/o/r/actions/workflows/ci.yml/runs?event=pull_request"
want="$want&head_sha=h1&status=success&per_page=100"
if grep -qxF "$want" "$work/log" &&
    grep -qxF "repos/o/r/commits/abc/pulls" "$work/log" &&
    grep -qxF "repos/o/r/check-runs/21/annotations?per_page=100" \
        "$work/log"; then
    echo "ok   asks for the merged pull request, its green runs and notes"
else
    echo "FAIL asked for: $(tr '\n' ' ' < "$work/log")"
    failures=$((failures + 1))
fi

# mark prints the note check reads.
got=$("$here/ci-tested-tree.sh" mark fast t1)
if [ "$got" = "::notice title=Tested tree::tree=t1 tier=fast" ]; then
    echo "ok   mark prints the annotation"
else
    echo "FAIL mark printed: $got"
    failures=$((failures + 1))
fi
if "$here/ci-tested-tree.sh" other > /dev/null 2>&1; then
    echo "FAIL an unknown mode is an error"
    failures=$((failures + 1))
else
    echo "ok   an unknown mode is an error"
fi

[ "$failures" -eq 0 ] || exit 1
echo "All ci-tested-tree.sh tests passed."
