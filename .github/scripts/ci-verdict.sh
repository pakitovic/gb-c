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
#   - an annotation says that the job or one of its steps passed its limit;
#   - none says that a command failed; and
#   - its log shows no test that failed before the cut. A test that hangs
#     is one: CTest stops it at the test's own limit and marks it
#     ***Timeout.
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
was_cut() { # job id
    local notes log marked
    notes=$("$GH" api "repos/$repo/check-runs/$1/annotations?per_page=100" \
        --jq '.[].message') || return 1
    grep -qE "$over" <<<"$notes" || return 1
    ! grep -q '^Process completed with exit code' <<<"$notes" || return 1
    log=$(mktemp)
    if ! "$GH" api "repos/$repo/actions/jobs/$1/logs" > "$log" \
        || [ ! -s "$log" ]; then
        rm -f "$log"
        return 1
    fi
    # CTest marks with *** every test that did not pass, and also the
    # skipped and the disabled ones, which are no failure.
    marked=$(sed -nE '/\*\*\*(Skipped|Not Run \(Disabled\))/d
        /Test +#[0-9]+: .*\*\*\*/p' "$log")
    rm -f "$log"
    [ -z "$marked" ]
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
