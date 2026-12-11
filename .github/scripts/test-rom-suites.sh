#!/usr/bin/env bash
# Tests rom-suites-table.py on a made-up inventory and JUnit file, with no
# build behind them. Run from anywhere: .github/scripts/test-rom-suites.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

ok() { # name condition...
    local name=$1
    shift
    if "$@"; then
        echo "ok   $name"
    else
        echo "FAIL $name"
        failures=$((failures + 1))
    fi
}
has() { grep -qF -- "$1" "$work/table.md"; }
hasnt() { ! has "$1"; }

# One test of the inventory: name, labels (JSON array), disabled or not.
test_json() {
    jq -n --arg name "$1" --argjson labels "$2" --argjson disabled "$3" '
        {name: $name, properties:
            ([{name: "LABELS", value: $labels}]
             + (if $disabled then [{name: "DISABLED", value: true}]
                else [] end))}'
}
inventory() { jq -s '{tests: .}' > "$work/inventory.json"; }
# The JUnit file: "<name> <status> [<skipped message>]" lines.
junit() {
    {
        echo '<?xml version="1.0" encoding="UTF-8"?><testsuite>'
        while read -r name status message; do
            if [ -n "$message" ]; then
                echo "<testcase name=\"$name\" status=\"$status\">"
                echo "<skipped message=\"$message\"/></testcase>"
            else
                echo "<testcase name=\"$name\" status=\"$status\"/>"
            fi
        done
        echo '</testsuite>'
    } > "$work/junit.xml"
}
table() {
    status=0
    python3 -I "$here/rom-suites-table.py" "$work/inventory.json" \
        "$work/junit.xml" "$work/absent.txt" > "$work/table.md" || status=$?
}

# Every state once in suite "one", and a second suite.
{
    test_json one-pass '["rom","suite-one"]' false
    test_json one-known '["rom","suite-one","known-failure"]' false
    test_json one-pending '["rom","suite-one","pending"]' false
    test_json one-held '["rom","suite-one","held-out"]' true
    test_json one-later '["rom","suite-one"]' true
    test_json one-skipped '["rom","suite-one"]' false
    test_json two-pass '["rom","suite-two"]' false
    test_json other '["rom"]' false
} | inventory
# The ROMs no test runs; a path may hold spaces.
cat > "$work/absent.txt" <<'ABSENT'
one no-model dir/a b.gbc
one no-verdict utils/tool.gb
ABSENT
junit <<'RUN'
one-pass run
one-known run
one-pending run
one-held disabled
one-later disabled
one-skipped notrun SKIP_RETURN_CODE=77
two-pass run
RUN
table
ok "all as noted: status 0" [ "$status" -eq 0 ]
ok "suite one: 7 ROMs, one a state, the tool not counted" \
    has "| one | 7 | 1 | 1 | 1 | 1 | 1 | 1 | 1 |  |"
ok "suite two" has "| two | 1 | 1 |  |  |  |  |  |  |  |"
ok "a test with no suite label is not counted" hasnt "other"
ok "known failures are named" has '- `one-known`'
ok "passes are not named" hasnt '- `one-pass`'
ok "the ROM with no verdict is named apart" \
    has 'Not counted, since they are not tests with a result: `utils/tool.gb`.'

# A test that fails turns the table red, whatever its labels.
junit <<'RUN'
one-pass run
one-known fail
one-pending run
one-held disabled
one-later disabled
one-skipped notrun SKIP_RETURN_CODE=77
two-pass fail
RUN
table
ok "a failure: status 1" [ "$status" -eq 1 ]
ok "a known failure that changed is FAILED" \
    has "| one | 7 | 1 |  | 1 | 1 | 1 | 1 | 1 | 1 |"
ok "the failed tests are named" has "**two: 1 FAILED**"

# A test CTest could not start is notrun too, but no skip: with no
# gb-romtest every ROM would otherwise count as skipped and the job pass.
junit <<'RUN'
one-pass notrun Unable to find executable: gb-romtest
one-known run
one-pending run
one-held disabled
one-later disabled
one-skipped notrun SKIP_RETURN_CODE=77
two-pass run
RUN
table
ok "a test that could not start: status 1" [ "$status" -eq 1 ]
ok "it is FAILED, and the real skip stays skipped" \
    has "| one | 7 |  | 1 | 1 | 1 | 1 | 1 | 1 | 1 |"

# A selected test the run never reached is not a pass.
junit <<'RUN'
two-pass run
RUN
table
ok "a test missing from the run: status 1" [ "$status" -eq 1 ]
ok "it counts as FAILED" has "**one: 4 FAILED**"

if [ "$failures" -ne 0 ]; then
    echo "$failures test(s) failed"
    exit 1
fi
echo "All rom-suites-table.py tests passed."
