#!/usr/bin/env bash
# Makes CTest start the longest tests first (.github/workflows/ci.yml,
# run_share).
#
#   ci-test-costs.sh <build directory> <weights>
#
# A parallel ctest starts tests in the order they are registered unless it
# knows what each costs, which it reads from the file its last run left in
# the build directory. A CI job has no last run, and the headless- and
# state- tests, the longest, are registered near the end: the longest of
# a shard started among the last and ran on alone. On the nightly run
# 51738636804 ARM's first shard spent its last seven minutes on one test.
# This writes that file from the list the shards are dealt by, <weights>
# (name and seconds a line, # for comments). CTest keeps the registered
# order for the tests without a weight, after the others, and a test's
# COST property comes before this file.
set -euo pipefail

build=$1 weights=$2

mkdir -p "$build/Testing/Temporary"
# A line is the test, how many times it has run and its mean seconds; the
# names of the tests that failed last follow the dashes, here none.
awk '$0 !~ /^#/ && NF == 2 { print $1, 1, $2 } END { print "---" }' \
    "$weights" > "$build/Testing/Temporary/CTestCostData.txt"
