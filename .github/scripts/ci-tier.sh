#!/usr/bin/env bash
# Picks the CI tier of a run (.github/workflows/ci.yml, "Tiers") and says
# whether a pull request is platform-sensitive. Prints two lines for
# $GITHUB_OUTPUT: tier=<full|fast|docs> and platform_sensitive=<bool>.
#
#   ci-tier.sh <event> <labels as JSON> <files>
#
# <files> lists the pull request's changed files, one a line, old names of
# renamed files included; an empty argument means they could not be listed.
# Every event but pull_request runs the full tier. On a pull request:
#   full  it carries the label full-ci, or touches what is
#         platform-sensitive, or its files could not be listed;
#   docs  every file is documentation the build does not read;
#   fast  anything else.
set -euo pipefail

event=$1 labels=$2 files=$3

# The CMake build, the workflow and what it runs, and tools/, which builds
# third-party code such as SameBoy. The CMake files under tests/ are left
# out: they are the test lists and the bench that most pull requests touch
# (17 of the 21 code pull requests #144 to #171), so counting them would
# send nearly every pull request to the full tier; main checks them on
# every target. Markdown is never platform-sensitive, under .github/ or
# tools/ either.
platform_paths='(^|/)CMakeLists\.txt$|\.cmake$|^CMakePresets\.json$|^cmake/|^\.github/|^tools/'
# Markdown and the licence, wherever they are: no Markdown file feeds the
# build (the active phase lives in cmake/GbActivePhase.cmake). The format
# job, which runs on every tier, checks the roadmap against it.
is_doc() {
    case "$1" in
    *.md | LICENSE) return 0 ;;
    *) return 1 ;;
    esac
}

tier=full
platform=true
if [ "$event" = pull_request ] && [ -n "$files" ]; then
    # Not a pipe: under pipefail, grep -q leaving at the first match can
    # kill the grep before it with SIGPIPE, and the pipe's status would
    # read as no match (ShellCheck SC2337).
    if ! grep -Eq "$platform_paths" \
        < <(grep -Ev '^tests/|\.md$' "$files"); then
        platform=false
    fi
    all_docs=true
    [ -s "$files" ] || all_docs=false
    while IFS= read -r file; do
        is_doc "$file" || all_docs=false
    done < "$files"
    if jq -e 'index("full-ci") != null' <<<"$labels" > /dev/null; then
        tier=full
    elif [ "$platform" = true ]; then
        tier=full
    elif [ "$all_docs" = true ]; then
        tier=docs
    else
        tier=fast
    fi
fi
echo "tier=$tier"
echo "platform_sensitive=$platform"
