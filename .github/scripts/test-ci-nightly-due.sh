#!/usr/bin/env bash
# Tests ci-nightly-due.sh with a fake gh. Run from anywhere:
# .github/scripts/test-ci-nightly-due.sh
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# The fake gh prints $FAKE_LAST as the --jq result, or fails when it is
# the word fail; it records the path it was asked for.
cat > "$work/gh" <<'EOF'
#!/usr/bin/env bash
printf '%s\n' "$2" > "$FAKE_LOG"
[ "$FAKE_LAST" != fail ] || exit 1
[ -z "$FAKE_LAST" ] || printf '%s\n' "$FAKE_LAST"
EOF
chmod +x "$work/gh"

# check <name> <expected due> <fake last run>
check() {
    local got
    got=$(GH="$work/gh" GITHUB_REPOSITORY=o/r FAKE_LOG="$work/log" \
        FAKE_LAST=$3 "$here/ci-nightly-due.sh" ci.yml abc 2> /dev/null)
    if [ "$got" = "due=$2" ]; then
        echo "ok   $1"
    else
        echo "FAIL $1: $got"
        failures=$((failures + 1))
    fi
}

check "green on the same commit: skipped" false "abc success"
check "green on another commit: due" true "def success"
check "red on the same commit: due again" true "abc failure"
check "cancelled on the same commit: due again" true "abc cancelled"
check "no earlier run: due" true ""
check "the API fails: due" true fail

if grep -q '^repos/o/r/actions/workflows/ci.yml/runs?event=schedule&branch=main&status=completed&per_page=1$' "$work/log"; then
    echo "ok   asks for the workflow's last finished nightly run on main"
else
    echo "FAIL the path asked for: $(cat "$work/log")"
    failures=$((failures + 1))
fi

[ "$failures" -eq 0 ] || exit 1
echo "All ci-nightly-due.sh tests passed."
