#!/usr/bin/env bash
# Tests report-ci.sh, ci-verdict.sh and ci-rerun-cuts.sh against a fake gh
# that serves canned jobs, annotations and logs and records every write.
# Run from anywhere: .github/scripts/test-report-ci.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The fake gh. FAKE_JOBS holds the jobs of the attempt FAKE_ATTEMPT of run
# 100, the only one it answers for, and FAKE_JOBS_2 a second page of them;
# FAKE_ISSUES the open issues, FAKE_COMMENTS their comments, FAKE_NEWEST the
# id of the newest push's run, and $work/notes-<job id> and
# $work/log-<job id> a job's annotations and log, whose call fails where
# there is no file. A path that contains FAKE_FAIL fails too. Like the
# runners' gh, it prints a log, which has terminal colours, only with
# --allow-escape-sequences; with FAKE_OLD_GH it does not know that flag.
# Writes go to $work/log.
cat > "$work/gh" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
[ "$1" = api ] || exit 2
shift
method=GET path= jq_filter= escapes=false
while [ $# -gt 0 ]; do
    case "$1" in
    -X) method=$2; shift 2 ;;
    --jq) jq_filter=$2; shift 2 ;;
    -f) fields="${fields:-} $2"; shift 2 ;;
    --silent) shift ;;
    --allow-escape-sequences)
        [ -z "${FAKE_OLD_GH:-}" ] || { echo "unknown flag: $1" >&2; exit 1; }
        escapes=true
        shift
        ;;
    *) path=$1; shift ;;
    esac
done
if [ "$method" != GET ]; then
    printf '%s %s %s\n' "$method" "$path" "${fields:-}" \
        | tr '\n' ' ' >> "$FAKE_LOG"
    echo >> "$FAKE_LOG"
    exit 0
fi
if [ -n "${FAKE_FAIL:-}" ] && [[ $path == *"$FAKE_FAIL"* ]]; then
    exit 1
fi
case "$path" in
*/actions/runs/100/attempts/"$FAKE_ATTEMPT"/jobs\?*page=1)
    data="{\"jobs\": $FAKE_JOBS}"
    ;;
*/actions/runs/100/attempts/"$FAKE_ATTEMPT"/jobs\?*page=2)
    data="{\"jobs\": ${FAKE_JOBS_2:-[]}}"
    ;;
*/actions/runs/100/attempts/"$FAKE_ATTEMPT"/jobs\?*) data='{"jobs": []}' ;;
*/workflows/ci.yml/runs\?event=push\&branch=main\&per_page=1)
    data="{\"workflow_runs\": [{\"id\": ${FAKE_NEWEST:-100}}]}"
    ;;
*/issues/*/comments\?*) data=${FAKE_COMMENTS:-[]} ;;
*/issues/[0-9]*)
    data=$(jq --argjson n "${path##*/}" '.[] | select(.number == $n)' \
        <<<"$FAKE_ISSUES")
    ;;
*/issues\?*) data=$FAKE_ISSUES ;;
*/check-runs/*/annotations\?*)
    id=$(sed -E 's|.*/check-runs/([0-9]+)/.*|\1|' <<<"$path")
    data=$(cat "$FAKE_DIR/notes-$id")
    ;;
*/actions/jobs/*/logs)
    id=$(sed -E 's|.*/jobs/([0-9]+)/.*|\1|' <<<"$path")
    if [ "$escapes" = false ] && [ -z "${FAKE_OLD_GH:-}" ]; then
        echo "the response contains terminal escape sequences" >&2
        exit 1
    fi
    cat "$FAKE_DIR/log-$id"
    # A read that breaks off half way.
    [ ! -e "$FAKE_DIR/broken-$id" ] || exit 1
    exit 0
    ;;
*) exit 2 ;;
esac
jq -r "$jq_filter" <<<"$data"
EOF
chmod +x "$work/gh"

job() { # name conclusion id
    printf '{"id": %d, "name": "%s", "conclusion": %s,
             "html_url": "https://example.invalid/job"}' "$3" "$1" "$2"
}
notes() { # job id, then its annotations
    local id=$1
    shift
    printf '%s\n' "$@" | jq -R '{message: .}' | jq -s . > "$work/notes-$id"
}
limit="The job has exceeded the maximum execution time of 2h0m0s"
canceled="The operation was canceled."
started="2026-12-23T08:00:00.1234567Z Test project /build/arm32
2026-12-23T08:41:15.1234567Z         Start    7: a"
passed="2026-12-23T08:41:56Z 1/4 Test #7: a ........   Passed   41.37 sec"
skipped="2026-12-23T08:41:57Z 2/4 Test #8: b ........***Skipped   0.04 sec
2026-12-23T08:41:57Z 3/4 Test #9: c ........***Not Run (Disabled)   0.00 sec"

ok=$(job "Linux x86-64 GCC" '"success"' 1)
red=$(job "Windows x64 MSVC" '"failure"' 2)
notes 2 "Process completed with exit code 8."
echo "$passed" > "$work/log-2"
# Cut by the job's limit, with skipped and disabled tests in its log.
cut=$(job "ARM 32-bit GCC (QEMU), shard 1/3" '"cancelled"' 3)
notes 3 "$limit" "$canceled"
printf '%s\n' "$started" "$passed" "$skipped" > "$work/log-3"
# Cut by a step's limit, which GitHub calls a failure.
step_cut=$(job "s390x big-endian GCC (QEMU), shard 4/5" '"failure"' 4)
notes 4 "The action 'Install cross toolchain and QEMU' has timed out after 10 minutes."
echo "Get:1 file:/etc/apt/apt-mirrors.txt" > "$work/log-4"
# Stopped by hand, or by GitHub before it got a runner.
stopped=$(job "PowerPC 32-bit big-endian GCC (QEMU), shard 1/6" '"cancelled"' 5)
notes 5 "$canceled"
printf '%s\n' "$started" "$passed" > "$work/log-5"
# Cut with a failed test behind it, one for each way CTest writes it.
failed_cut=()
id=10
for mark in "***Failed    0.10 sec" "***Timeout 1500.02 sec" \
    "***Exception: SegFault  0.20 sec" "***Not Run   0.00 sec"; do
    failed_cut+=("$(job "ARM 32-bit GCC (QEMU), shard 2/3" '"cancelled"' $id)")
    notes $id "$limit" "$canceled"
    printf '%s\n' "$started" "$passed" "$skipped" \
        "2026-12-23T08:41:58Z 4/4 Test #10: d ........$mark" > "$work/log-$id"
    id=$((id + 1))
done
# Cut with a test still running, started at a time of the day before the
# cut's: 30 minutes is not a hang, and one second more is.
running() { # job id, start, cut
    notes "$1" "$limit" "$canceled"
    printf '%s\n' "$started" "$passed" \
        "2026-12-23T$2.1234567Z         Start 3927: slow" \
        "2026-12-23T$3.1234567Z ##[error]The operation was canceled." \
        > "$work/log-$1"
}
slow=$(job "ARM 32-bit GCC (QEMU), shard 4/6" '"cancelled"' 20)
running 20 08:42:00 09:12:00
hung=$(job "ARM 32-bit GCC (QEMU), shard 4/6" '"cancelled"' 21)
running 21 08:42:00 09:12:01
slow_midnight=$(job "ARM 32-bit GCC (QEMU), shard 4/6" '"cancelled"' 22)
running 22 23:50:00 00:10:00
hung_midnight=$(job "ARM 32-bit GCC (QEMU), shard 4/6" '"cancelled"' 23)
running 23 23:50:00 00:30:00
# A test left running in one ctest call is not running in the next.
next_call=$(job "ARM 32-bit GCC (QEMU), shard 4/6" '"cancelled"' 24)
notes 24 "$limit" "$canceled"
printf '%s\n' "2026-12-23T07:00:00.1Z         Start 9: old" "$started" \
    "$passed" > "$work/log-24"
# Over the job's limit, in a job whose log shows no CTest.
no_ctest=$(job "Static analysis" '"cancelled"' 25)
notes 25 "$limit" "$canceled"
echo "2026-12-23T08:41:56.1Z src/core/cpu.c:1:1: error: a finding" \
    > "$work/log-25"
timed_out=$(job "Linux x86-64 GCC, dev" '"timed_out"' 2)
# Over the limit, but a command had failed first.
failed_first=$(job "Linux x86-64 Clang" '"failure"' 6)
notes 6 "Process completed with exit code 1." "$limit"
printf '%s\n' "$started" "$passed" > "$work/log-6"
# Cut, but its log, or its annotations, cannot be read.
no_log=$(job "ARM 32-bit GCC (QEMU), shard 3/3" '"cancelled"' 7)
notes 7 "$limit" "$canceled"
empty_log=$(job "ARM 32-bit GCC (QEMU), shard 3/3" '"cancelled"' 8)
notes 8 "$limit" "$canceled"
: > "$work/log-8"
broken_log=$(job "ARM 32-bit GCC (QEMU), shard 3/3" '"cancelled"' 26)
notes 26 "$limit" "$canceled"
printf '%s\n' "$started" "$passed" > "$work/log-26"
: > "$work/broken-26"
no_notes=$(job "ARM 32-bit GCC (QEMU), shard 3/3" '"cancelled"' 9)
printf '%s\n' "$started" "$passed" > "$work/log-9"
self=$(job "Report" null 99)
reported=$(job "Report" '"success"' 99)
not_reported=$(job "Report" '"skipped"' 99)

failures=0
# check <name> <event> <this run's jobs> <open issues> <expected log lines>
# ATTEMPT is the run's attempt, 1 unless set. SCRIPT is the script to run.
check() {
    local name=$1 event=$2 jobs=$3 issues=$4 expected=$5 got
    : > "$work/log"
    if ! GH="$work/gh" FAKE_LOG="$work/log" FAKE_ISSUES="$issues" \
        FAKE_DIR="$work" RUN_ID=100 RUN_ATTEMPT="${ATTEMPT:-1}" \
        RUN_EVENT="$event" \
        FAKE_JOBS="[$jobs]" FAKE_ATTEMPT="${ATTEMPT:-1}" \
        GITHUB_REPOSITORY=o/r GITHUB_RUN_ID=100 \
        GITHUB_RUN_ATTEMPT="${ATTEMPT:-1}" \
        GITHUB_EVENT_NAME="$event" GITHUB_SERVER_URL=https://example.invalid \
        GITHUB_SHA=abc "$here/${SCRIPT:-report-ci.sh}" > "$work/out" 2>&1; then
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

report() { # run id
    printf '[This run](https://example.invalid/o/r/actions/runs/%d) of main' \
        "$1"
}
main_issue='[{"number": 5, "title": "CI: main is red"}]'
night_issue='[{"number": 6, "title": "CI: the nightly run is red"}]'
both_issues='[{"number": 5, "title": "CI: main is red"},
              {"number": 7, "title": "CI: main was cut by a time limit"}]'
a_pr='[{"number": 8, "title": "CI: main is red", "pull_request": {}}]'

check "green main, no issue: nothing" push "$ok,$self" '[]' ""
check "red main opens the issue" push "$ok,$red,$self" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
cut_opens="POST repos/o/r/issues  title=CI: main was cut by a time limit"
check "a cut opens the issue that blocks nothing" \
    push "$ok,$cut,$self" '[]' "$cut_opens"
FAKE_OLD_GH=1 check "a cut is read with a gh that lacks the flag" \
    push "$ok,$cut,$self" '[]' "$cut_opens"
check "a cut leaves the red issue" push "$ok,$cut" "$main_issue" "$cut_opens"
ATTEMPT=2 check "a second cut comments on it" \
    push "$ok,$cut" "$both_issues" "POST repos/o/r/issues/7/comments"
ATTEMPT=2 check "a second cut at night opens the night's" \
    schedule "$ok,$step_cut" '[]' \
    "POST repos/o/r/issues  title=CI: the nightly run was cut by a time limit"
for fine in "$slow" "$slow_midnight" "$next_call"; do
    check "a slow test is no hang" push "$fine" '[]' "$cut_opens"
done
for bad in "$hung" "$hung_midnight"; do
    check "a cut with a hung test is red" push "$bad" '[]' \
        "POST repos/o/r/issues  title=CI: main is red"
done
check "a cut with no CTest in its log is red" push "$no_ctest" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "a job that timed out is not green" push "$timed_out" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
FAKE_JOBS_2="[$red]" check "the second page of jobs counts" push "$ok" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "a cut beside a failure is red" push "$cut,$red" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "a failure beside a cut is red" push "$red,$cut" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
for bad in "${failed_cut[@]}"; do
    check "a cut with a failed test is red" push "$bad" '[]' \
        "POST repos/o/r/issues  title=CI: main is red"
done
check "a cut after a failed command is red" push "$failed_first" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
for bad in "$no_log" "$empty_log" "$broken_log" "$no_notes"; do
    check "a cut that cannot be read is red" push "$bad" '[]' \
        "POST repos/o/r/issues  title=CI: main is red"
done
check "green main closes both issues" push "$ok" "$both_issues" \
    "POST repos/o/r/issues/5/comments
PATCH repos/o/r/issues/5  state=closed
POST repos/o/r/issues/7/comments
PATCH repos/o/r/issues/7  state=closed"
for text in "$(report 99)" "$(report 100)" "See $(report 101)"; do
    FAKE_COMMENTS="[{\"body\": \"$text\"}]" \
        check "a green run closes what no newer run reported" \
        push "$ok" "$main_issue" "POST repos/o/r/issues/5/comments
PATCH repos/o/r/issues/5  state=closed"
done
newer="[{\"body\": \"$(report 101)\"}, {\"body\": \"$(report 99)\"}]"
ATTEMPT=2 FAKE_COMMENTS=$newer \
    check "an older run leaves an issue a newer one commented on" \
    push "$ok" "$main_issue" ""
ATTEMPT=2 check "and one that a newer run opened" push "$ok" \
    "[{\"number\": 5, \"title\": \"CI: main is red\",
       \"body\": \"$(report 101)\"}]" ""
# What the script cannot read, it does not close: it fails, and the run's
# job Report is red.
for path in issues/5 issues/5/comments; do
    : > "$work/log"
    if GH="$work/gh" FAKE_LOG="$work/log" FAKE_ISSUES="$main_issue" \
        FAKE_DIR="$work" FAKE_JOBS="[$ok]" FAKE_ATTEMPT=1 \
        FAKE_FAIL="$path" GITHUB_REPOSITORY=o/r GITHUB_RUN_ID=100 \
        GITHUB_RUN_ATTEMPT=1 GITHUB_EVENT_NAME=push \
        GITHUB_SERVER_URL=https://example.invalid GITHUB_SHA=abc \
        "$here/report-ci.sh" > "$work/out" 2>&1 || [ -s "$work/log" ]; then
        echo "FAIL an issue whose $path cannot be read is not closed"
        failures=$((failures + 1))
    else
        echo "ok   an issue whose $path cannot be read is not closed"
    fi
done
check "red main again comments" push "$red" "$main_issue" \
    "POST repos/o/r/issues/5/comments"
check "green main closes the issue" push "$ok" "$main_issue" \
    "POST repos/o/r/issues/5/comments
PATCH repos/o/r/issues/5  state=closed"
check "green main leaves the nightly issue" push "$ok" "$night_issue" ""
check "a pull request with the title is not the issue" push "$red" "$a_pr" \
    "POST repos/o/r/issues  title=CI: main is red"
check "a job stopped by hand is red" push "$ok,$stopped" '[]' \
    "POST repos/o/r/issues  title=CI: main is red"
check "red nightly opens its own issue" schedule "$red,$ok" '[]' \
    "POST repos/o/r/issues  title=CI: the nightly run is red"
check "green nightly closes its issue" schedule "$ok" "$night_issue" \
    "POST repos/o/r/issues/6/comments
PATCH repos/o/r/issues/6  state=closed"
check "a pull request reports nothing" pull_request "$red" '[]' ""
check "a manual run reports nothing" workflow_dispatch "$red" '[]' ""
# ci.yml sets REPORT_EVENT for a manual run asked to run as the nightly one.
REPORT_EVENT=schedule check "a manual nightly run opens the nightly issue" \
    workflow_dispatch "$red" '[]' \
    "POST repos/o/r/issues  title=CI: the nightly run is red"
REPORT_EVENT=schedule check "a manual nightly run closes the nightly issue" \
    workflow_dispatch "$ok" "$night_issue" \
    "POST repos/o/r/issues/6/comments
PATCH repos/o/r/issues/6  state=closed"

SCRIPT=ci-rerun-cuts.sh
again="POST repos/o/r/actions/runs/100/rerun-failed-jobs"
FAKE_NEWEST=101 check "nor is a push that a newer one follows" \
    push "$cut,$reported" '[]' ""
FAKE_NEWEST=101 check "but a night is, whatever was pushed" \
    schedule "$cut,$reported" '[]' "$again"
check "a cut run is run again" push "$ok,$cut,$step_cut,$reported" '[]' "$again"
ATTEMPT=2 check "but only once" push "$ok,$cut,$reported" '[]' ""
check "a red run is not" push "$cut,$red,$reported" '[]' ""
check "nor a green one" push "$ok,$reported" '[]' ""
check "nor one that reports nothing" push "$cut,$not_reported" '[]' ""

# The workflow that runs it finds the CI by its name.
workflows=$here/../workflows
if grep -qx 'name: CI' "$workflows/ci.yml" \
    && grep -qx '    workflows: \[CI\]' "$workflows/ci-rerun-cuts.yml"; then
    echo "ok   ci-rerun-cuts.yml follows the workflow CI"
else
    echo "FAIL ci-rerun-cuts.yml does not name ci.yml's workflow"
    failures=$((failures + 1))
fi

[ "$failures" -eq 0 ] || exit 1
echo "All report-ci.sh tests passed."
