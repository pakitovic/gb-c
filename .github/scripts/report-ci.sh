#!/usr/bin/env bash
# Reports a run of the CI on main (push, the fast tier) or of the nightly run
# (schedule) as a GitHub issue, so a red main is seen and blocks merges
# (AGENTS.md, "Way of working"; .github/workflows/ci.yml, "Tiers").
#
#   - A job that failed, was cut by its time limit or was cancelled opens
#     the event's issue, or adds a comment to it when it is already open.
#   - A run with no such job closes the event's issue.
#
# The macOS job is not among them: it runs in a workflow of its own
# (ci-macos.yml), which is read by hand and reports nothing (maintainer's
# decision, 2026-12-11).
#
# REPORT_EVENT, when set, replaces GITHUB_EVENT_NAME: a manual run asked
# to run as the nightly one (ci.yml, workflow_dispatch) reports as schedule.
#
# Reads GITHUB_REPOSITORY, GITHUB_RUN_ID, GITHUB_RUN_ATTEMPT,
# GITHUB_EVENT_NAME, GITHUB_SERVER_URL and GITHUB_SHA, and calls gh (GH_TOKEN
# with actions: read and issues: write). GH names the gh to run, which
# test-report-ci.sh replaces with a fake. REPORT_JOB is this job's own name,
# left out of the verdict.
set -euo pipefail

GH=${GH:-gh}
repo=$GITHUB_REPOSITORY
report_job=${REPORT_JOB:-Report}

event=${REPORT_EVENT:-$GITHUB_EVENT_NAME}
case "$event" in
push) what="main" title="CI: main is red" ;;
schedule) what="the nightly run" title="CI: the nightly run is red" ;;
*)
    echo "Nothing to report for the event $event."
    exit 0
    ;;
esac

# Every job of one attempt of a run, as one JSON array. The REST endpoint
# returns at most 100 jobs a page.
run_jobs() {
    local path=$1 page=1 chunk all='[]'
    while :; do
        chunk=$("$GH" api "$path?per_page=100&page=$page" --jq '.jobs')
        [ "$(jq 'length' <<<"$chunk")" -gt 0 ] || break
        all=$(jq -s 'add' <(printf '%s' "$all") <(printf '%s' "$chunk"))
        page=$((page + 1))
    done
    printf '%s' "$all"
}

# The number of the open issue with this exact title, or nothing.
open_issue() {
    "$GH" api "repos/$repo/issues?state=open&per_page=100" \
        --jq "[.[] | select(.pull_request == null and .title == \"$1\")
               | .number] | first // empty"
}

# Opens the issue, or comments on it when it is already open.
raise() {
    local issue_title=$1 body=$2 number
    number=$(open_issue "$issue_title")
    if [ -n "$number" ]; then
        "$GH" api -X POST "repos/$repo/issues/$number/comments" \
            -f body="$body" --silent
        echo "Commented on issue #$number: $issue_title"
    else
        "$GH" api -X POST "repos/$repo/issues" -f title="$issue_title" \
            -f body="$body" --silent
        echo "Opened an issue: $issue_title"
    fi
}

# Closes the issue, if it is open, with a comment that says why.
settle() {
    local issue_title=$1 body=$2 number
    number=$(open_issue "$issue_title")
    [ -n "$number" ] || return 0
    "$GH" api -X POST "repos/$repo/issues/$number/comments" \
        -f body="$body" --silent
    "$GH" api -X PATCH "repos/$repo/issues/$number" -f state=closed --silent
    echo "Closed issue #$number: $issue_title"
}

run_url="$GITHUB_SERVER_URL/$repo/actions/runs/$GITHUB_RUN_ID"
jobs=$(run_jobs \
    "repos/$repo/actions/runs/$GITHUB_RUN_ID/attempts/$GITHUB_RUN_ATTEMPT/jobs")

bad=$(jq -r --arg self "$report_job" '.[] | select(.name != $self
        and (.conclusion == "failure" or .conclusion == "timed_out"
             or .conclusion == "cancelled"))
    | "- [\(.name)](\(.html_url)): \(.conclusion)"' <<<"$jobs")

if [ -n "$bad" ]; then
    raise "$title" "[This run]($run_url) of $what, at $GITHUB_SHA, is red:

$bad

A job reported as cancelled was cut by its time limit or stopped by hand.
No code change is merged while this issue is open (AGENTS.md, \"Way of
working\"); a green run of $what closes it."
else
    settle "$title" "[This run]($run_url) of $what, at $GITHUB_SHA, is green."
fi
