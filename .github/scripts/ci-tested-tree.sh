#!/usr/bin/env bash
# Lets a push to main skip what its pull request already tested
# (.github/workflows/ci.yml, "Tiers"; maintainer's decision, 2026-12-22).
#
#   ci-tested-tree.sh mark <tier> <tree>
#   ci-tested-tree.sh check <commit> <tree>
#
# A pull request's run tests GitHub's merge of the pull request into main
# as main stood then, and a squash merge writes a commit whose files are
# that merge's when main has not moved since; if it has, the files differ,
# and nobody tested them together. Git names a commit's files by its tree,
# so two commits with the same tree hold the same code, whatever their
# history.
#
# mark, in the Tier job of a pull request's run, prints the annotation
# that records the tree the run tests and its tier: the run's verdict
# stays with GitHub, and its jobs' annotations are the one place the API
# gives back that a run of another event can read.
#
# check, in the Tier job of a push to main, prints one line for
# $GITHUB_OUTPUT, tested=<true|false>: true when the pull request that the
# commit merged has a green run of ci.yml (or of ci-full-label.yml, which
# runs ci.yml's full tier for the label full-ci), in the fast or full tier,
# whose recorded tree is this commit's tree. A push to main runs the fast
# tier, and a pull request's fast tier runs the same jobs and tests
# (ci.yml, CI_TIER), so that run's verdict is the one this push would give.
# Anything else runs: no pull request (a push by hand), a run of the docs
# tier, a run that recorded no tree (one from before this script), an open
# issue "CI: main is red" or "CI: main was cut by a time limit" (whose next
# green run of main closes it, report-ci.sh, and a push that ran nothing
# would leave it open), and any API call that fails.
#
# Reads GITHUB_REPOSITORY and calls gh (GH_TOKEN with contents, pull-requests,
# actions and issues: read). GH names the gh to run, which
# test-ci-tested-tree.sh replaces with a fake.
set -euo pipefail

GH=${GH:-gh}
title="Tested tree"

mode=${1:-}
case "$mode" in
mark)
    tier=$2 tree=$3
    echo "::notice title=$title::tree=$tree tier=$tier"
    exit 0
    ;;
check) sha=$2 tree=$3 ;;
*)
    echo "usage: ci-tested-tree.sh mark <tier> <tree>" >&2
    echo "       ci-tested-tree.sh check <commit> <tree>" >&2
    exit 2
    ;;
esac

repo=repos/$GITHUB_REPOSITORY

# Prints the verdict and stops.
verdict() {
    echo "$2" >&2
    echo "tested=$1"
    exit 0
}
api_failed() {
    verdict false "::warning::Could not read $1; this push runs."
}

# The titles report-ci.sh gives the issues; test-ci-tested-tree.sh checks
# that the two scripts spell them the same.
red_title="CI: main is red"
cut_title="CI: main was cut by a time limit"
issues=$("$GH" api "$repo/issues?state=open&per_page=100" \
    --jq "[.[] | select(.pull_request == null
                        and (.title == \"$red_title\"
                             or .title == \"$cut_title\"))] | length") ||
    api_failed "the open issues"
[ "$issues" = 0 ] ||
    verdict false "An issue on main's CI is open; this push runs."

# The pull request this commit merged into main, and its last head.
head=$("$GH" api "$repo/commits/$sha/pulls" \
    --jq '[.[] | select(.merged_at != null and .base.ref == "main")]
          | first // empty | .head.sha') ||
    api_failed "the pull request of $sha"
[ -n "$head" ] || verdict false "No pull request merged $sha; this push runs."

# The pull request's green runs: ci.yml's own, and the full tier that the
# label full-ci starts from ci-full-label.yml, whose jobs carry its job's
# name in front ("Full tier / Tier").
for workflow in ci.yml ci-full-label.yml; do
    runs=$("$GH" api \
        "$repo/actions/workflows/$workflow/runs?event=pull_request&head_sha=$head&status=success&per_page=100" \
        --jq '.workflow_runs[].id') || api_failed "the runs of $head"
    for run in $runs; do
        job=$("$GH" api "$repo/actions/runs/$run/jobs?per_page=100" \
            --jq '[.jobs[] | select(.name == "Tier"
                                    or (.name | endswith(" / Tier")))]
                  | first // empty | .id') ||
            api_failed "the jobs of run $run"
        [ -n "$job" ] || continue
        notes=$("$GH" api "$repo/check-runs/$job/annotations?per_page=100" \
            --jq ".[] | select(.title == \"$title\") | .message") ||
            api_failed "the annotations of run $run"
        while IFS= read -r note; do
            case "$note" in
            "tree=$tree tier=fast" | "tree=$tree tier=full")
                verdict true "Run $run of its pull request tested this tree \
($tree) and passed; this push runs nothing."
                ;;
            esac
        done <<<"$notes"
    done
done

verdict false "No green run of the pull request tested $tree; this push runs."
