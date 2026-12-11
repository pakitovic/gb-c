#!/usr/bin/env bash
# Tests report-ci.sh against a fake gh that serves canned jobs and records
# every write. Run from anywhere: .github/scripts/test-report-ci.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The fake gh. FAKE_JOBS_<run id> holds a run's jobs, FAKE_ISSUES the open
# issues, FAKE_NIGHTS the earlier nightly runs' ids; writes go to $work/log.
cat > "$work/gh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
[ "$1" = api ] || exit 2
shift
method=GET path= jq_filter=
while [ $# -gt 0 ]; do
    case "$1" in
    -X) method=$2; shift 2 ;;
    --jq) jq_filter=$2; shift 2 ;;
    -f) fields="${fields:-} $2"; shift 2 ;;
    --silent) shift ;;
    *) path=$1; shift ;;
    esac
done
if [ "$method" != GET ]; then
    printf '%s %s %s\n' "$method" "$path" "${fields:-}" \
        | tr '\n' ' ' >> "$FAKE_LOG"
    echo >> "$FAKE_LOG"
    exit 0
fi
case "$path" in
*/actions/runs/*/jobs\?*)
    id=$(sed -E 's|.*/actions/runs/([0-9]+)/.*|\1|' <<<"$path")
    var=FAKE_JOBS_$id
    case "$path" in
    *page=1) data="{\"jobs\": ${!var}}" ;;
    *) data='{"jobs": []}' ;;
    esac
    ;;
*/actions/runs\?*) data="{\"workflow_runs\": $FAKE_NIGHTS}" ;;
*/issues\?*) data=$FAKE_ISSUES ;;
*) exit 2 ;;
esac
jq -r "$jq_filter" <<<"$data"
EOF
chmod +x "$work/gh"

job() { # name conclusion runner_id steps
    printf '{"id": %d, "name": "%s", "conclusion": %s, "runner_id": %d,
             "html_url": "https://example.invalid/job", "steps": %s}' \
        "$RANDOM" "$1" "$2" "$3" "$4"
}
ok=$(job "Linux x86-64 GCC" '"success"' 7 '[{}]')
red=$(job "Windows x64 MSVC" '"failure"' 7 '[{}]')
cut=$(job "ARM 32-bit GCC (QEMU), shard 1/3" '"cancelled"' 7 '[{}]')
mac=$(job "macOS ARM64 Clang" '"success"' 7 '[{}]')
mac_red=$(job "macOS ARM64 Clang" '"failure"' 7 '[{}]')
no_mac=$(job "macOS ARM64 Clang" '"cancelled"' 0 '[]')
self=$(job "Report" null 7 '[{}]')

failures=0
# check <name> <event> <this run's jobs> <open issues> <expected log lines>
check() {
    local name=$1 event=$2 jobs=$3 issues=$4 expected=$5 got
    : > "$work/log"
    if ! GH="$work/gh" FAKE_LOG="$work/log" FAKE_ISSUES="$issues" \
        FAKE_JOBS_100="[$jobs]" \
        FAKE_JOBS_98="${JOBS_98:-[$ok,$mac]}" \
        FAKE_JOBS_99="${JOBS_99:-[$ok,$mac]}" \
        FAKE_NIGHTS='[{"id": 100}, {"id": 99}, {"id": 98}, {"id": 97}]' \
        GITHUB_REPOSITORY=o/r GITHUB_RUN_ID=100 GITHUB_RUN_ATTEMPT=1 \
        GITHUB_EVENT_NAME="$event" GITHUB_SERVER_URL=https://example.invalid \
        GITHUB_SHA=abc "$here/report-ci.sh" > "$work/out" 2>&1; then
        echo "FAIL $name: the script failed"
        cat "$work/out"
        failures=$((failures + 1))
        return
    fi
    got=$(sed -E 's/ body=.*//; s/ +$//' "$work/log")
    if [ "$got" != "$expected" ]; then
        echo "FAIL $name"
        echo "  expected: $expected"
        echo "  got:      $got"
        failures=$((failures + 1))
    else
        echo "ok   $name"
    fi
}

main_issue='[{"number": 5, "title": "CI: main is red"}]'
night_issue='[{"number": 6, "title": "CI: the nightly run is red"}]'
mac_issue='[{"number": 7, "title": "CI: macOS has had no runner for three nights"}]'
a_pr='[{"number": 8, "title": "CI: main is red", "pull_request": {}}]'

check "green main, no issue: nothing" push "$ok,$mac,$self" '[]' ""
check "red main opens the issue" push "$ok,$red,$self" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "a cut job counts as red" push "$ok,$cut" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "red main again comments" push "$red" "$main_issue" \
    "POST repos/o/r/issues/5/comments"
check "green main closes the issue" push "$ok,$mac" "$main_issue" \
    "POST repos/o/r/issues/5/comments
PATCH repos/o/r/issues/5  state=closed"
check "green main leaves the nightly issue" push "$ok" "$night_issue" ""
check "a pull request with the title is not the issue" push "$red" "$a_pr" \
    "POST repos/o/r/issues  title=CI: main is red"
check "macOS with no runner is not red" push "$ok,$no_mac" '[]' ""
check "macOS with no runner still closes" push "$ok,$no_mac" "$main_issue" \
    "POST repos/o/r/issues/5/comments
PATCH repos/o/r/issues/5  state=closed"
check "a macOS failure is red" push "$ok,$mac_red" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "red nightly opens its own issue" schedule "$red,$mac" '[]' \
    "POST repos/o/r/issues  title=CI: the nightly run is red"
check "one night with no macOS: nothing" schedule "$ok,$no_mac" '[]' ""
JOBS_99="[$ok,$no_mac]" check "two nights with no macOS: nothing" \
    schedule "$ok,$no_mac" '[]' ""
JOBS_99="[$ok,$no_mac]" JOBS_98="[$ok,$no_mac]" check \
    "three nights with no macOS open the macOS issue" \
    schedule "$ok,$no_mac" '[]' \
    "POST repos/o/r/issues  title=CI: macOS has had no runner for three nights"
check "a nightly macOS run closes the macOS issue" schedule "$ok,$mac" \
    "$mac_issue" "POST repos/o/r/issues/7/comments
PATCH repos/o/r/issues/7  state=closed"
check "a pull request reports nothing" pull_request "$red" '[]' ""

[ "$failures" -eq 0 ] || exit 1
echo "All report-ci.sh tests passed."
