#!/usr/bin/env bash
# Picks the CI tier of a run (.github/workflows/ci.yml, "Tiers") and says
# whether a pull request is platform-sensitive. Prints two lines for
# $GITHUB_OUTPUT: tier=<full|fast|docs|skip> and platform_sensitive=<bool>.
#
#   ci-tier.sh <event> <action> <added label> <labels as JSON> <files>
#
# <files> lists the pull request's changed files, one a line, old names of
# renamed files included; an empty argument means they could not be listed.
# Every event but pull_request runs the full tier. On a pull request:
#   skip  a label other than full-ci was added: nothing new to check;
#   full  it carries the label full-ci, or touches what is
#         platform-sensitive, or its files could not be listed;
#   docs  every file is documentation the build does not read;
#   fast  anything else.
set -euo pipefail

event=$1 action=$2 label=$3 labels=$4 files=$5

# The CMake build, the workflow and what it runs, and tools/, which builds
# third-party code such as SameBoy.
platform_paths='(^|/)CMakeLists\.txt$|\.cmake$|^CMakePresets\.json$|^cmake/|^\.github/|^tools/'
# Markdown and the licence, but for the roadmap: tests/CMakeLists.txt reads
# the active phase from it.
is_doc() {
    case "$1" in
    docs/ROADMAP.md) return 1 ;;
    *.md | LICENSE) return 0 ;;
    *) return 1 ;;
    esac
}

tier=full
platform=true
if [ "$event" = pull_request ] && [ -n "$files" ]; then
    if ! grep -Eq "$platform_paths" "$files"; then
        platform=false
    fi
    all_docs=true
    [ -s "$files" ] || all_docs=false
    while IFS= read -r file; do
        is_doc "$file" || all_docs=false
    done < "$files"
    if [ "$action" = labeled ] && [ "$label" != full-ci ]; then
        tier=skip
    elif jq -e 'index("full-ci") != null' <<<"$labels" > /dev/null; then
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
