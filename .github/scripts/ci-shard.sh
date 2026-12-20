#!/usr/bin/env bash
# Prints the tests of one shard of a sharded CI job (.github/workflows/
# ci.yml, run_tests), one name a line.
#
#   ci-shard.sh <shard> <shards> <names> [<weights>]
#
# <names> lists the tests a ctest call selects, one a line, the same in
# every shard of the job. The tests named in <weights> (name and seconds a
# line, # for comments; .github/ci-test-weights.txt by default) are dealt
# first, the longest first, each to the shard that holds the fewest seconds
# so far, so no shard collects the long ones. The rest are put in the
# order of a checksum of their names and go to every <shards>-th position
# of that order: the shards get the same number of tests, and which tests
# does not follow CTest's order. In that order the lists repeat with a
# period (a test once per model, the state- and headless- copies of a
# ROM), so every n-th by position gave one shard the slow one of each
# group: on the nightly run 49010991961 s390x's three shards took 44, 55
# and 86 minutes. The canaries go to every shard, since each builds on its
# own runner. Every shard computes the same deal, so together they run
# each test once.
set -euo pipefail

shard=$1 shards=$2 names=$3
weights=${4:-$(dirname "$0")/../ci-test-weights.txt}

LC_ALL=C awk -v k="$shard" -v n="$shards" '
    BEGIN {
        for (i = 1; i < 256; i++)
            ord[sprintf("%c", i)] = i
        # The checksum, then the name among equals; the second awk keeps
        # every n-th line and drops the checksum.
        deal = "LC_ALL=C sort -k1,1n -k2 | awk -v k=" k " -v n=" n \
            " \"(NR - k) % n == 0 { sub(/^[0-9]+ /, \\\"\\\"); print }\""
    }
    FILENAME == ARGV[1] {
        if ($0 !~ /^#/ && NF == 2)
            weight[$1] = $2
        next
    }
    /^(test_build_mode|test_byte_order|test_data_model|selftest_[a-z]+_canary)$/ {
        print
        next
    }
    $0 in weight {
        heavy[++heavies] = $0
        next
    }
    {
        # Squared at every step, and three times more at the end, so
        # names that differ in their last character (a1, a2; @dmg-b,
        # @dmg-c) do not get neighbouring checksums. Below 2^53 in awk.
        sum = 0
        for (i = 1; i <= length($0) + 3; i++)
            sum = (sum * sum + ord[substr($0, i, 1)] + 12345) % 1000003
        print sum, $0 | deal
    }
    END {
        close(deal)
        # Longest first, by name among equals: an insertion sort, since
        # the list is a few hundred names at most.
        for (i = 2; i <= heavies; i++) {
            name = heavy[i]
            for (j = i - 1; j >= 1; j--) {
                other = heavy[j]
                if (weight[other] > weight[name] ||
                    (weight[other] == weight[name] && other < name))
                    break
                heavy[j + 1] = other
            }
            heavy[j + 1] = name
        }
        for (i = 1; i <= heavies; i++) {
            to = 1
            for (s = 2; s <= n; s++)
                if (load[s] < load[to])
                    to = s
            load[to] += weight[heavy[i]]
            if (to == k)
                print heavy[i]
        }
    }
' "$weights" "$names"
