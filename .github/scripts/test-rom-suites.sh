#!/usr/bin/env bash
# Tests rom-suites-table.py on a made-up inventory, JUnit file and lists of
# tests and absent ROMs, with no build behind them. Run from anywhere:
# .github/scripts/test-rom-suites.sh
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
# The inventory, and the list of tests: each test named <rom>[@<model>]
# runs the ROM <rom>.gb of the suite its label names.
inventory() {
    jq -s '{tests: .}' > "$work/inventory.json"
    jq -r '.tests[] | .name as $n
        | (.properties[] | select(.name == "LABELS") | .value[]
           | select(startswith("suite-")) | .[6:])
        | "\(.) \($n) src:\($n | split("@")[0]).gb"' \
        "$work/inventory.json" \
        > "$work/tests.txt"
}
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
        "$work/junit.xml" "$work/tests.txt" "$work/absent.txt" \
        > "$work/table.md" 2> "$work/stderr.txt" || status=$?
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

# A ROM run on several models counts once, with its best result; a test
# of it that leaves its noted result still makes it FAILED.
{
    test_json blob '["rom","suite-one","known-failure"]' false
    test_json blob@dmg-c '["rom","suite-one"]' false
    test_json both '["rom","suite-one"]' false
    test_json both@mgb '["rom","suite-one"]' false
    test_json kept '["rom","suite-one","known-failure"]' false
    test_json kept@dmg-c '["rom","suite-one","held-out"]' true
    test_json late '["rom","suite-one","held-out"]' true
    test_json late@dmg-0 '["rom","suite-one"]' true
} | inventory
: > "$work/absent.txt"
junit <<'RUN'
blob run
blob@dmg-c run
both run
both@mgb run
kept run
kept@dmg-c disabled
late disabled
late@dmg-0 disabled
RUN
table
ok "several models: status 0" [ "$status" -eq 0 ]
ok "four ROMs: two pass, one known failure, one held-out" \
    has "| one | 4 | 2 | 1 |  | 1 |  |  |  |  |"
ok "the ROM that passes on its reference's model is named with both" \
    has '- `blob@dmg-c` (known failure: `blob`)'
ok "a known failure with a held-out test stays a known failure" \
    has '- `kept`'
ok "a ROM passed is not a known failure" hasnt '- `blob`'

junit <<'RUN'
blob run
blob@dmg-c run
both run
both@mgb fail
kept run
kept@dmg-c disabled
late disabled
late@dmg-0 disabled
RUN
table
ok "one model of a ROM fails: status 1" [ "$status" -eq 1 ]
ok "the ROM is FAILED though another model passes it" \
    has "| one | 4 | 1 | 1 |  | 1 |  |  |  | 1 |"
ok "its failed test is named" has '- `both@mgb`'

# What the best result hides is still said: a held-out test of another
# model, and a skipped one, which also raises the run's warning.
{
    test_json one '["rom","suite-one"]' false
    test_json one@dmg-c '["rom","suite-one","held-out"]' true
    test_json two '["rom","suite-one"]' false
    test_json two@mgb '["rom","suite-one"]' false
    test_json three '["rom","suite-one"]' false
} | inventory
junit <<'RUN'
one run
one@dmg-c disabled
two run
two@mgb notrun SKIP_RETURN_CODE=77
three notrun SKIP_RETURN_CODE=77
RUN
table
warns() { grep -qF -- "$1" "$work/stderr.txt"; }
ok "hidden tests: status 0" [ "$status" -eq 0 ]
ok "two ROMs pass and one is skipped" \
    has "| one | 3 | 2 |  |  |  |  |  | 1 |  |"
ok "the held-out test behind a pass is named" \
    has "one: 1 held-out tests, not run, of ROMs counted by another"
ok "the skipped test behind a pass is named" \
    has "one: 1 skipped tests of ROMs counted by another"
ok "the warning counts both skipped tests" \
    warns "::warning::2 tests of the ROM suites were skipped"

# The same test name in two sources is two ROMs.
{
    test_json same '["rom","suite-one"]' false
    test_json other '["rom","suite-one","known-failure"]' false
} | inventory
printf 'one same a:x.gb\none other b:x.gb\n' > "$work/tests.txt"
junit <<'RUN'
same run
other run
RUN
table
ok "one path in two sources is two ROMs" \
    has "| one | 2 | 1 | 1 |  |  |  |  |  |  |"
ok "no skip, no warning" [ ! -s "$work/stderr.txt" ]

# A test the build's list gives no ROM is an error, not a guess.
: > "$work/tests.txt"
table
ok "a test with no ROM listed: status 2" [ "$status" -eq 2 ]
ok "and no table" [ ! -s "$work/table.md" ]

if [ "$failures" -ne 0 ]; then
    echo "$failures test(s) failed"
    exit 1
fi
echo "All rom-suites-table.py tests passed."
