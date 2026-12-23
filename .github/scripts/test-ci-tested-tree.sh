#!/usr/bin/env bash
# Tests ci-tested-tree.sh with a fake gh. Run from anywhere:
# .github/scripts/test-ci-tested-tree.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# The fake gh answers each path with JSON shaped like the API's, from a
# FIX_* variable, and passes it through jq with the --jq filter it was
# given, as gh does, so the script's filters are tested too: FIX_ISSUES
# (the open issues), FIX_PULLS (the commit's pull requests), FIX_RUNS_CI
# and FIX_RUNS_LABEL (the green runs of ci.yml and ci-full-label.yml),
# FIX_JOBS_<run> and FIX_NOTES_<job>. A missing variable answers as an
# empty list. It fails on a path that contains FAKE_FAIL, and logs every
# path it is asked for.
cat > "$work/gh" <<'EOF'
#!/usr/bin/env bash
path=$2 filter=$4
printf '%s\n' "$path" >> "$FAKE_LOG"
if [ -n "${FAKE_FAIL:-}" ] && [[ $path == *"$FAKE_FAIL"* ]]; then
    exit 1
fi
case "$path" in
*/issues\?*) json=${FIX_ISSUES:-[]} ;;
*/commits/*/pulls) json=${FIX_PULLS:-[]} ;;
*/workflows/ci.yml/runs\?*) json=${FIX_RUNS_CI:-'{"workflow_runs":[]}'} ;;
*/workflows/ci-full-label.yml/runs\?*)
    json=${FIX_RUNS_LABEL:-'{"workflow_runs":[]}'}
    ;;
*/actions/runs/*/jobs\?*)
    run=${path#*/actions/runs/}
    var=FIX_JOBS_${run%%/*}
    json=${!var:-'{"jobs":[]}'}
    ;;
*/check-runs/*/annotations\?*)
    job=${path#*/check-runs/}
    var=FIX_NOTES_${job%%/*}
    json=${!var:-[]}
    ;;
*) exit 1 ;;
esac
jq -r "$filter" <<<"$json"
EOF
chmod +x "$work/gh"

# JSON helpers for the fixtures.
runs() { # runs <id>...
    jq -cn '{workflow_runs: [$ARGS.positional[] | {id: tonumber}]}' \
        --args "$@"
}
job() { # job <id> <name>
    jq -cn --arg id "$1" --arg name "$2" \
        '{jobs: [{id: 99, name: "Format"}, {id: ($id | tonumber),
                  name: $name}]}'
}
note() { # note <title> <message>...
    local title=$1
    shift
    jq -cn --arg t "$title" \
        '[$ARGS.positional[] | {title: $t, message: .,
                                annotation_level: "notice"}]' --args "$@"
}
issue() { # issue <title> [pull request]
    if [ "${2:-}" = pr ]; then
        jq -cn --arg t "$1" '[{number: 7, title: $t, pull_request: {}}]'
    else
        jq -cn --arg t "$1" '[{number: 7, title: $t}]'
    fi
}
pull() { # pull <merged_at or null> <base> <head>
    jq -cn --arg m "$1" --arg b "$2" --arg h "$3" \
        '[{number: 5, merged_at: (if $m == "null" then null else $m end),
           base: {ref: $b}, head: {sha: $h}}]'
}

merged=$(pull 2026-12-22T10:00:00Z main h1)

# check <name> <expected tested> [VAR=value...]: runs check on commit abc
# with tree t1. By default no issue is open, pull request 5 merged head h1
# into main, and its green ci.yml run 11 has the Tier job 21, which
# recorded tree t1 in the fast tier.
check() {
    local name=$1 want=$2 got
    shift 2
    : > "$work/log"
    got=$(env GH="$work/gh" GITHUB_REPOSITORY=o/r FAKE_LOG="$work/log" \
        FIX_ISSUES='[]' FIX_PULLS="$merged" FIX_RUNS_CI="$(runs 11)" \
        FIX_JOBS_11="$(job 21 Tier)" \
        FIX_NOTES_21="$(note 'Tested tree' 'tree=t1 tier=fast')" "$@" \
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
    FIX_NOTES_21="$(note 'Tested tree' 'tree=t1 tier=full')"
check "main moved after the run (another tree): runs" false \
    FIX_NOTES_21="$(note 'Tested tree' 'tree=t0 tier=fast')"
check "a tree that only starts like this one: runs" false \
    FIX_NOTES_21="$(note 'Tested tree' 'tree=t10 tier=fast')"
check "the run was of the docs tier: runs" false \
    FIX_NOTES_21="$(note 'Tested tree' 'tree=t1 tier=docs')"
check "the run recorded no tree: runs" false FIX_NOTES_21='[]'
check "a note of another title with the tree: runs" false \
    FIX_NOTES_21="$(note 'Other' 'tree=t1 tier=fast')"
check "the note is on a job that is not Tier: runs" false \
    FIX_JOBS_11="$(job 21 Report)"
check "the run has no Tier job: runs" false FIX_JOBS_11='{"jobs":[]}'
check "no green run of the pull request: runs" false \
    FIX_RUNS_CI="$(runs)"
check "an older run tested this tree, the newer another: skipped" true \
    FIX_RUNS_CI="$(runs 12 11)" FIX_JOBS_12="$(job 22 Tier)" \
    FIX_NOTES_22="$(note 'Tested tree' 'tree=t0 tier=fast')"
check "a run with two notes, the second this tree: skipped" true \
    FIX_NOTES_21="$(note 'Tested tree' 'tree=t0 tier=fast' \
        'tree=t1 tier=fast')"
check "a full-ci label run (Full tier / Tier) tested it: skipped" true \
    FIX_RUNS_CI="$(runs)" FIX_RUNS_LABEL="$(runs 13)" \
    FIX_JOBS_13="$(job 23 'Full tier / Tier')" \
    FIX_NOTES_23="$(note 'Tested tree' 'tree=t1 tier=full')"
check "a label run's job that only ends in Tier: runs" false \
    FIX_RUNS_CI="$(runs)" FIX_RUNS_LABEL="$(runs 13)" \
    FIX_JOBS_13="$(job 23 'Full tier / NotTier')" \
    FIX_NOTES_23="$(note 'Tested tree' 'tree=t1 tier=full')"
check "no pull request merged the commit: runs" false FIX_PULLS='[]'
check "the pull request is not merged: runs" false \
    FIX_PULLS="$(pull null main h1)"
check "the pull request merged into another branch: runs" false \
    FIX_PULLS="$(pull 2026-12-22T10:00:00Z other h1)"
check "the issue CI: main is red is open: runs" false \
    FIX_ISSUES="$(issue 'CI: main is red')"
check "the issue of a cut is open: runs" false \
    FIX_ISSUES="$(issue 'CI: main was cut by a time limit')"
check "an open issue of another title: skipped" true \
    FIX_ISSUES="$(issue 'CI: the nightly run is red')"
check "a pull request titled CI: main is red: skipped" true \
    FIX_ISSUES="$(issue 'CI: main is red' pr)"
check "the issues cannot be read: runs" false FAKE_FAIL=/issues
check "the pull request cannot be read: runs" false FAKE_FAIL=/pulls
check "the runs cannot be read: runs" false FAKE_FAIL=/workflows/
check "the label runs cannot be read: runs" false \
    FAKE_FAIL=ci-full-label.yml FIX_NOTES_21='[]'
check "the jobs cannot be read: runs" false FAKE_FAIL=/jobs
check "the annotations cannot be read: runs" false FAKE_FAIL=/annotations

# The paths it asks for: green pull request runs at the merged head.
check "asks for the paths" false FIX_NOTES_21='[]'
ok=true
for want in "repos/o/r/commits/abc/pulls" \
    "repos/o/r/check-runs/21/annotations?per_page=100"; do
    grep -qxF "$want" "$work/log" || ok=false
done
for workflow in ci.yml ci-full-label.yml; do
    want="repos/o/r/actions/workflows/$workflow/runs?event=pull_request"
    want="$want&head_sha=h1&status=success&per_page=100"
    grep -qxF "$want" "$work/log" || ok=false
done
if [ "$ok" = true ]; then
    echo "ok   asks for the merged pull request, its green runs and notes"
else
    echo "FAIL asked for: $(tr '\n' ' ' < "$work/log")"
    failures=$((failures + 1))
fi

# The issues this script looks for are the ones report-ci.sh opens.
if grep -qF ' title="CI: main is red"' "$here/report-ci.sh" &&
    grep -qF 'red_title="CI: main is red"' "$here/ci-tested-tree.sh" &&
    grep -qF 'cut_title="CI: main was cut by a time limit"' \
        "$here/report-ci.sh" &&
    grep -qF 'cut_title="CI: main was cut by a time limit"' \
        "$here/ci-tested-tree.sh"; then
    echo "ok   both scripts name main's two issues"
else
    echo "FAIL report-ci.sh and ci-tested-tree.sh name different issues"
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
