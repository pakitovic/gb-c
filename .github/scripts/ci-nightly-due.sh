#!/usr/bin/env bash
# Says whether tonight's nightly run has anything new to check
# (.github/workflows/ci.yml, "Tiers"). The nightly run checks main only
# when main has changed since the last one passed (maintainer's decision,
# 2026-12-21): if the newest finished nightly run of this workflow was
# green on this very commit, tonight's would repeat its verdict. Prints
# one line for $GITHUB_OUTPUT: due=<true|false>.
#
#   ci-nightly-due.sh <target> <commit>
#
# <target> is ci.yml's input target: empty for the run named CI, whose
# nights are ci.yml's runs, and macos for ci-macos.yml's. Each workflow's
# runs are its own, so each skips by its own last night.
#
# Only scheduled runs count: a manual run as the nightly one, after a fix,
# leaves the next night to run the same commit again, one night spent to
# stay on the safe side. A red last night runs again, so a runner's slip
# does not leave its issue open until the next merge, and so does any
# doubt: no earlier run, or an API call that fails. A night that was
# skipped counts as green on its commit, so the skips chain until main
# moves.
#
# Reads GITHUB_REPOSITORY and calls gh (GH_TOKEN with actions: read). GH
# names the gh to run, which test-ci-nightly-due.sh replaces with a fake.
set -euo pipefail

GH=${GH:-gh}
target=$1 sha=$2
case "$target" in
"") workflow=ci.yml ;;
macos) workflow=ci-macos.yml ;;
*)
    echo "ci-nightly-due.sh: unknown target: $target" >&2
    exit 2
    ;;
esac

runs="repos/$GITHUB_REPOSITORY/actions/workflows/$workflow/runs"
query="event=schedule&branch=main&status=completed&per_page=1"
if ! last=$("$GH" api "$runs?$query" \
    --jq '.workflow_runs[0] // empty | "\(.head_sha) \(.conclusion)"'); then
    echo "::warning::Could not read the last nightly run; this one runs." >&2
    echo "due=true"
    exit 0
fi

if [ "$last" = "$sha success" ]; then
    echo "Main has not changed since the last green nightly run ($sha)." >&2
    echo "due=false"
else
    echo "The last nightly run: ${last:-none}." >&2
    echo "due=true"
fi
