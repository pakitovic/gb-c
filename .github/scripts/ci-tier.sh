#!/usr/bin/env bash
# Picks the CI tier of a run (.github/workflows/ci.yml, "Tiers"). Prints
# one line for $GITHUB_OUTPUT: tier=<full|fast|docs>.
#
#   ci-tier.sh <event> <labels as JSON> <files>
#
# <files> lists the pull request's changed files, one a line, old names of
# renamed files included; an empty argument means they could not be listed.
# The nightly run and a manual run take the full tier, and a push to main
# the fast one: the full tier is the nightly run's (maintainer's decision,
# 2026-12-21). On a pull request:
#   full  it carries the label full-ci, which its author adds when the
#         change has a reason to behave differently on another target
#         (AGENTS.md, "Way of working", lists them); no file sends a pull
#         request there on its own;
#   docs  every file is documentation the build does not read;
#   fast  anything else, a failure to list the files included.
set -euo pipefail

event=$1 labels=$2 files=$3

# Markdown and the licence, wherever they are: no Markdown file feeds the
# build (the active phase lives in cmake/GbActivePhase.cmake). The format
# job, which runs on every tier, checks the roadmap against it.
is_doc() {
    case "$1" in
    *.md | LICENSE) return 0 ;;
    *) return 1 ;;
    esac
}

case "$event" in
schedule | workflow_dispatch) tier=full ;;
pull_request)
    all_docs=true
    if [ -z "$files" ] || [ ! -s "$files" ]; then
        all_docs=false
    else
        while IFS= read -r file; do
            is_doc "$file" || all_docs=false
        done < "$files"
    fi
    if jq -e 'index("full-ci") != null' <<<"$labels" > /dev/null; then
        tier=full
    elif [ "$all_docs" = true ]; then
        tier=docs
    else
        tier=fast
    fi
    ;;
*) tier=fast ;;
esac

echo "tier=$tier"
