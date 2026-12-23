#!/usr/bin/env bash
# Runs again, once, the jobs of a CI run of main that only a time limit cut
# (ci-verdict.sh; .github/workflows/ci-rerun-cuts.yml). On another runner
# the same job usually ends: a cut says how slow the runner was, not that
# the code fails. report-ci.sh has already opened the issue that blocks
# nothing, so a cut that this script fails to run again stays in sight.
#
# A push that a newer push to main follows is not run again: the newer
# run tests its code too, and GitHub keeps one run waiting behind the one
# in progress, so the second attempt could take the place of the newest
# commit's.
#
# Only a run that reports is run again: a push to main and the nightly run,
# by hand on main too (the job Report, ci.yml).
#
# Reads GITHUB_REPOSITORY, RUN_ID, RUN_ATTEMPT and RUN_EVENT, and calls gh
# (GH_TOKEN with actions: write). GH names the gh to run, which the test
# replaces.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
GH=${GH:-gh}
repo=$GITHUB_REPOSITORY

if [ "$RUN_ATTEMPT" -ne 1 ]; then
    echo "Attempt $RUN_ATTEMPT: a run is run again only once."
    exit 0
fi

reported=$("$GH" api \
    "repos/$repo/actions/runs/$RUN_ID/attempts/1/jobs?per_page=100&page=1" \
    --jq '[.jobs[] | select(.name == "Report" and .conclusion == "success")]
          | length')
if [ "$reported" -eq 0 ]; then
    echo "This run reports nothing, so it is not run again."
    exit 0
fi

newest=0
if [ "$RUN_EVENT" = push ]; then
    newest=$("$GH" api \
        "repos/$repo/actions/workflows/ci.yml/runs?event=push&branch=main&per_page=1" \
        --jq '.workflow_runs[0].id // 0')
fi
if [ "$newest" -gt "$RUN_ID" ]; then
    echo "Run $newest of a newer push follows, so this one is not run again."
    exit 0
fi

answer=$("$here/ci-verdict.sh" "$RUN_ID" 1)
echo "$answer"
if [ "$(head -n 1 <<<"$answer")" = cut ]; then
    # The failed and the cancelled jobs, and those that need them: Report.
    "$GH" api -X POST "repos/$repo/actions/runs/$RUN_ID/rerun-failed-jobs" \
        --silent
    echo "Running the cut jobs again."
fi
