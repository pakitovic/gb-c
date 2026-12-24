#!/usr/bin/env bash
# Reports a run of the CI on main (push, the fast tier) or of the nightly run
# (schedule) as a GitHub issue, so a red main is seen and blocks merges
# (AGENTS.md, "Way of working"; .github/workflows/ci.yml, "Tiers").
#
#   - A job that failed or was cancelled opens the event's issue, or adds
#     a comment to it when it is already open. It blocks merges.
#   - A run whose only bad jobs were cut by a time limit, with no failed
#     test (ci-verdict.sh), opens an issue of its own, which blocks
#     nothing, and is run again once (ci-rerun-cuts.sh). It says nothing of
#     the code, so it does not close the red issue either (maintainer's
#     decision, 2026-12-23).
#   - A run with no such job closes both of the event's issues, but one
#     that a newer run has opened or commented on: a second attempt can end
#     after a newer run, and says nothing of the newer code.
#
# The macOS jobs are not among them: they run in a workflow of their own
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

here=$(cd "$(dirname "$0")" && pwd)
GH=${GH:-gh}
repo=$GITHUB_REPOSITORY

event=${REPORT_EVENT:-$GITHUB_EVENT_NAME}
case "$event" in
push)
    what="main"
    title="CI: main is red"
    cut_title="CI: main was cut by a time limit"
    ;;
schedule)
    what="the nightly run"
    title="CI: the nightly run is red"
    cut_title="CI: the nightly run was cut by a time limit"
    ;;
*)
    echo "Nothing to report for the event $event."
    exit 0
    ;;
esac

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

# The newest run that reported on an issue, from the sentence that opens
# this script's own texts, or 0. Other texts may name runs too.
newest_report() {
    local filter
    # shellcheck disable=SC2016 # a jq filter, not a shell expansion
    filter='.[] | (.body // "")
            | capture("^\\[This run\\]\\([^)]*/actions/runs/(?<id>[0-9]+)\\)").id'
    {
        echo 0 \
            && "$GH" api "repos/$repo/issues/$1" --jq "[.] | $filter" \
            && "$GH" api "repos/$repo/issues/$1/comments?per_page=100" \
                --jq "$filter"
    } | sort -n | tail -n 1
}

# Closes the issue, if it is open, with a comment that says why.
settle() {
    local issue_title=$1 body=$2 number newest
    number=$(open_issue "$issue_title")
    [ -n "$number" ] || return 0
    newest=$(newest_report "$number")
    if [ "$newest" -gt "$GITHUB_RUN_ID" ]; then
        echo "Issue #$number stays open: the newer run $newest reported on it."
        return 0
    fi
    "$GH" api -X POST "repos/$repo/issues/$number/comments" \
        -f body="$body" --silent
    "$GH" api -X PATCH "repos/$repo/issues/$number" -f state=closed --silent
    echo "Closed issue #$number: $issue_title"
}

run_url="$GITHUB_SERVER_URL/$repo/actions/runs/$GITHUB_RUN_ID"
answer=$("$here/ci-verdict.sh" "$GITHUB_RUN_ID" "$GITHUB_RUN_ATTEMPT")
verdict=$(head -n 1 <<<"$answer")
bad=$(tail -n +2 <<<"$answer")

case "$verdict" in
red)
    raise "$title" "[This run]($run_url) of $what, at $GITHUB_SHA, is red:

$bad

A job reported as cancelled was stopped by hand or by GitHub.
No code change is merged while this issue is open (AGENTS.md, \"Way of
working\"); a green run of $what closes it."
    ;;
cut)
    if [ "$GITHUB_RUN_ATTEMPT" -eq 1 ]; then
        next="Its cut jobs run again once on their own (ci-rerun-cuts.yml),
unless a newer push to main follows."
    else
        next="This was not its first attempt. A shard cut twice may be too long
for its limit, not only on a slow runner."
    fi
    raise "$cut_title" "[This run]($run_url) of $what, at $GITHUB_SHA, was cut by a time limit:

$bad

This issue blocks no merge (AGENTS.md, \"Way of working\"). $next A green
run of $what closes it."
    ;;
green)
    for issue_title in "$title" "$cut_title"; do
        settle "$issue_title" \
            "[This run]($run_url) of $what, at $GITHUB_SHA, is green."
    done
    ;;
*)
    echo "::error::ci-verdict.sh answered \"$verdict\""
    exit 1
    ;;
esac
