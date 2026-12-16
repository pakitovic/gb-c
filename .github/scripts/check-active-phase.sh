#!/usr/bin/env bash
# Checks that docs/ROADMAP.md marks exactly one phase in progress ([~]) and
# that it is the active phase of cmake/GbActivePhase.cmake. A lint over the
# documentation, run by the format job on every pull request, documentation
# only included: the build never reads the roadmap, so without it a roadmap
# change that forgot the CMake file would merge unnoticed (maintainer's
# decision, 2026-12-16).
#
#   check-active-phase.sh [<roadmap> <cmake file>]
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
roadmap=${1:-$root/docs/ROADMAP.md}
cmake=${2:-$root/cmake/GbActivePhase.cmake}

active=$(sed -n 's/^set(GB_ACTIVE_PHASE \([0-9][0-9]*\))$/\1/p' "$cmake")
if [ -z "$active" ]; then
    echo "$cmake: no set(GB_ACTIVE_PHASE <n>) line" >&2
    exit 1
fi
in_progress=$(sed -n 's/^## Phase \([0-9][0-9]*\) .*`\[~\]`$/\1/p' \
    "$roadmap")
if [ "$in_progress" != "$active" ]; then
    # None, two or more, or the wrong one.
    marked=$(tr '\n' ' ' <<<"$in_progress")
    echo "$roadmap marks in progress ([~]) phase(s) '$marked', but" \
        "$cmake sets GB_ACTIVE_PHASE $active: mark exactly that one" \
        "and change both together" >&2
    exit 1
fi
echo "Active phase $active, marked [~] in the roadmap."
