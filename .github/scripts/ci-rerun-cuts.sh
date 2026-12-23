#!/usr/bin/env bash
# Runs again, once, the jobs of a CI run of main that only a time limit cut
# (ci-verdict.sh; .github/workflows/ci-rerun-cuts.yml). On another runner
# the same job usually ends: a cut says how slow the runner was, not that
# the code fails. A second cut is left to report-ci.sh.
#
# Only a run that reports is run again: a push to main and the nightly run,
# by hand on main too (the job Report, ci.yml).
#
# Reads GITHUB_REPOSITORY, RUN_ID and RUN_ATTEMPT, and calls gh (GH_TOKEN
# with actions: write). GH names the gh to run, which the test replaces.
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

answer=$("$here/ci-verdict.sh" "$RUN_ID" 1)
echo "$answer"
if [ "$(head -n 1 <<<"$answer")" = cut ]; then
    # The failed and the cancelled jobs, and those that need them: Report.
    "$GH" api -X POST "repos/$repo/actions/runs/$RUN_ID/rerun-failed-jobs" \
        --silent
    echo "Running the cut jobs again."
fi
