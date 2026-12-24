#!/usr/bin/env bash
# Says how one attempt of a CI run ended, for report-ci.sh and
# ci-rerun-cuts.sh. The first line of its output is the verdict:
#
#   green  no job failed, was cut or was cancelled;
#   cut    every job that did not end was cut by a time limit, and none of
#          them had a failed test: the run says nothing of the code;
#   red    anything else.
#
# The lines after it name the jobs that did not end well, as a Markdown
# list.
#
# GitHub's runners vary: the same tests have taken up to 3.5 times longer
# on one than on another (the nightly run of 2026-12-23, ci.yml's header),
# so a limit cuts a job now and then with nothing wrong in it. The
# conclusion does not tell that from a job stopped by hand, or from a
# failure where only one step has a limit, so a job counts as cut only when
#
#   - an annotation says that the job or one of its steps passed its limit.
#     The steps with a limit only install tools; the job's limit counts
#     only once CTest had started, since the log of clang-tidy or of the ROM
#     reports does not show here what they had found;
#   - none says that a command failed;
#   - its log shows no test that failed before the cut; and
#   - no test had been running for more than 30 minutes at the cut. CTest
#     stops a hung test at the test's own limit (25 minutes, 50 under
#     QEMU) and marks it ***Timeout, but the job's limit may come first.
#     The longest in a real cut had run for 7 minutes (s390x's fifth
#     shard, 2026-12-23). A test that hangs in both attempts within the
#     last 30 minutes of the job still reads as a cut.
#
# Any doubt, a call to the API that fails included, makes the job red.
#
# Usage: ci-verdict.sh <run id> <attempt>. Reads GITHUB_REPOSITORY and calls
# gh (GH_TOKEN with actions: read). GH names the gh to run, which the tests
# replace with a fake. REPORT_JOB is the report job's name, left out of the
# verdict, since it is still running when it asks.
set -euo pipefail

GH=${GH:-gh}
repo=$GITHUB_REPOSITORY
report_job=${REPORT_JOB:-Report}
run=$1 attempt=$2

# Every job of the attempt, as one JSON array. The REST endpoint returns
# at most 100 jobs a page.
path=repos/$repo/actions/runs/$run/attempts/$attempt/jobs
page=1 jobs='[]'
while :; do
    chunk=$("$GH" api "$path?per_page=100&page=$page" --jq '.jobs')
    [ "$(jq 'length' <<<"$chunk")" -gt 0 ] || break
    jobs=$(jq -s 'add' <(printf '%s' "$jobs") <(printf '%s' "$chunk"))
    page=$((page + 1))
done

over="^The (job has exceeded the maximum execution time|action '.*' has timed out)"
# Reads a job's log and prints why it was not only cut, or nothing.
read -r -d '' why_failed <<'AWK' || true
# The seconds of the day of a line's time, 2026-12-23T08:41:56.9567943Z.
function seconds(line) {
    return substr(line, 12, 2) * 3600 + substr(line, 15, 2) * 60 \
        + substr(line, 18, 2)
}
function check_running(   test, ran) {
    for (test in started) {
        ran = now - started[test]
        if (ran < 0)
            ran += 86400
        if (ran > 1800)
            print "test " test " had been running for " ran " s"
    }
}
/^.?.?.?[0-9]+-[0-9]+-[0-9]+T[0-9:.]+Z / {
    sub(/^[^0-9]*/, "")
    now = seconds($0)
}
/Z Test project / {
    ctest = 1
    split("", started)
}
/Z +Start +[0-9]+: / {
    test = $3
    sub(/:.*/, "", test)
    started[test] = now
}
/ Test +#[0-9]+: / {
    test = $0
    sub(/^.* Test +#/, "", test)
    sub(/:.*/, "", test)
    delete started[test]
    # CTest marks with *** every test that did not pass, and also the
    # skipped and the disabled ones, which are no failure.
    if (/\*\*\*/ && !/\*\*\*(Skipped|Not Run \(Disabled\))/)
        print "test " test " failed"
}
END {
    check_running()
    if (job_limit && !ctest)
        print "no test had started"
}
AWK

# A job's log has terminal colours, which the gh of the runners refuses to
# print without the flag (the nightly run 51525342644, 2026-12-24, whose
# cut was read as red); an older gh does not know the flag. Both calls
# keep their messages, so that the log shows why a read failed.
job_log() { # job id
    local path=repos/$repo/actions/jobs/$1/logs
    "$GH" api --allow-escape-sequences "$path" \
        || "$GH" api "$path"
}

was_cut() { # job id
    local notes log why job_limit=0
    notes=$("$GH" api "repos/$repo/check-runs/$1/annotations?per_page=100" \
        --jq '.[].message') || return 1
    grep -qE "$over" <<<"$notes" || return 1
    ! grep -q '^Process completed with exit code' <<<"$notes" || return 1
    ! grep -q '^The job has exceeded' <<<"$notes" || job_limit=1
    log=$(mktemp)
    if ! job_log "$1" > "$log" || [ ! -s "$log" ]; then
        rm -f "$log"
        return 1
    fi
    why=$(awk -v job_limit="$job_limit" "$why_failed" "$log") || why=unread
    rm -f "$log"
    [ -z "$why" ] || echo "Job $1: $why" >&2
    [ -z "$why" ]
}

verdict=green list=''
while IFS=$'\t' read -r id conclusion url name; do
    [ -n "$id" ] || continue
    if was_cut "$id"; then
        [ "$verdict" = red ] || verdict="cut"
        conclusion="cut by a time limit, no test failed"
    else
        verdict=red
    fi
    list+="- [$name]($url): $conclusion"$'\n'
done < <(jq -r --arg self "$report_job" '.[] | select(.name != $self
        and (.conclusion == "failure" or .conclusion == "timed_out"
             or .conclusion == "cancelled"))
    | [.id, .conclusion, .html_url, .name] | @tsv' <<<"$jobs")

printf '%s\n%s' "$verdict" "$list"
