#!/usr/bin/env bash
# Prints the build jobs of a run as the JSON array of its matrix
# (.github/workflows/ci.yml, "Tiers" and "macOS runs apart").
#
#   ci-matrix.sh <tier> <target> [<matrix file>]
#
# <tier> is fast, full or docs; the jobs are those of .github/ci-matrix.json
# that name it, so docs has none. <target> is empty for the run named CI,
# which takes every job but the macOS ones, and macos for ci-macos.yml,
# which takes the macOS jobs alone. Any other target is an error.
set -euo pipefail

tier=$1 target=$2
matrix=${3:-$(cd "$(dirname "$0")" && pwd)/../ci-matrix.json}
case "$target" in
"" | macos) ;;
*)
    echo "ci-matrix.sh: unknown target: $target" >&2
    exit 2
    ;;
esac
jq -c --arg tier "$tier" --arg target "$target" \
    '[.[] | select(.tiers | index($tier))
      | select((.name | startswith("macOS")) == ($target == "macos"))
      | del(.tiers)]' "$matrix"
