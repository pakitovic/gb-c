#!/usr/bin/env python3
"""Prints the ROM suites' count as a Markdown table.

  rom-suites-table.py <inventory.json> <junit.xml> <tests.txt> <absent.txt>

The inventory is `ctest --show-only=json-v1 -L '^suite-'` and the JUnit
file the same selection's run (`ctest --output-junit`). Each test labelled
suite-<name> runs a ROM of that suite (cmake/GbRomSuite.cmake), and the
tests file, <build>/rom-suites-tests.txt, says which, a line each: <suite>
<test> <source>:<path>. The absent file, <build>/rom-suites-absent.txt,
names the suite's ROMs that no test runs: <suite> <reason> <path>. A test
is in one of these states:

  pass           it ran and gave the result its list expects: pass.
  known failure  it ran and failed the way its list notes (known-failure).
  pending        its mechanism or model has not landed in the active phase.
  held-out       disabled: a held-out test of the active phase.
  later phase    disabled: a test of a phase that has not started.
  skipped        its ROM or boot ROM could not be fetched: gb-romtest
                 said so with its skip code (SKIP_RETURN_CODE in JUnit).
  FAILED         it ran and left its noted result, or did not run at all,
                 whatever the reason (no executable, for one).

A ROM counts once. Several tests may run it, one a model its reference was
verified on, and the older lists also run it on the DMG-B against another
revision's picture, so the ROM takes the best state among its tests, in
the order above: a ROM that fails on one model and passes on the model of
its reference is a ROM gb-c passes. But a single FAILED test makes its ROM
FAILED, since that is a result that changed. A ROM named absent with the
reason no-model (it needs a CGB, AGB or SGB) counts as "no model"; one
with no-verdict is not a test and stays out of the total.

The best state hides the others, so the tests of a ROM that were skipped
or are held-out while another test gives the ROM its result are named
under the table, and every skipped test, hidden or not, is counted in a
::warning:: on standard error: the count is then not the suite's.

The exit status
is 1 if any ROM is FAILED, 2 if a test has no ROM listed, 0 otherwise.
"""

import json
import sys
import xml.etree.ElementTree as ET

COLUMNS = [
    ("pass", "Pass"),
    ("known", "Known failure"),
    ("pending", "Pending"),
    ("held-out", "Held-out, not run"),
    ("later", "Later phase"),
    ("no-model", "No model yet"),
    ("skipped", "Skipped"),
    ("failed", "FAILED"),
]
# The states whose ROMs are named under the table.
LISTED = ["failed", "known", "pending", "held-out", "later", "skipped"]
# A ROM's state is the first of these that one of its tests has.
BEST = ["failed", "pass", "known", "pending", "held-out", "later", "skipped"]


def state_of(labels, disabled, status):
    if disabled:
        return "held-out" if "held-out" in labels else "later"
    if status == "skipped":
        return "skipped"
    if status != "run":
        # Failed, or selected and never run: either way not its result.
        return "failed"
    if "pending" in labels:
        return "pending"
    if "known-failure" in labels:
        return "known"
    return "pass"


def main(inventory_path, junit_path, tests_path, absent_path):
    with open(inventory_path, encoding="utf-8") as f:
        inventory = json.load(f)
    rom_of = {}
    with open(tests_path, encoding="utf-8") as f:
        for line in f:
            if line.strip():
                suite, test, rom = line.rstrip("\n").split(" ", 2)
                rom_of[(suite, test)] = rom
    statuses = {}
    for case in ET.parse(junit_path).getroot().iter("testcase"):
        status = case.get("status")
        # CTest writes notrun both for a test that returned its skip code
        # and for one it could not start; only the first is a skip.
        if status == "notrun":
            skipped = case.find("skipped")
            message = "" if skipped is None else skipped.get("message", "")
            status = ("skipped" if message.startswith("SKIP_RETURN_CODE=")
                      else "notrun")
        statuses[case.get("name")] = status

    # suite -> ROM -> state -> the ROM's tests in that state.
    roms = {}
    for test in inventory["tests"]:
        props = {p["name"]: p["value"] for p in test.get("properties", [])}
        labels = props.get("LABELS", [])
        names = [label[6:] for label in labels if label.startswith("suite-")]
        if len(names) != 1:
            continue
        rom = rom_of.get((names[0], test["name"]))
        if rom is None:
            print(f"{tests_path}: no ROM for the test {test['name']}",
                  file=sys.stderr)
            return 2
        state = state_of(labels, props.get("DISABLED", False),
                         statuses.get(test["name"]))
        roms.setdefault(names[0], {}).setdefault(rom, {}).setdefault(
            state, []).append(test["name"])
    suites = {}
    no_verdict = {}
    elsewhere = {}
    hidden = {}
    skipped_tests = 0
    for suite, by_rom in roms.items():
        for states in by_rom.values():
            best = next(key for key in BEST if key in states)
            names = sorted(states[best])
            # A ROM passed is named by a test that passes it; its other
            # tests, in other states, are not the ROM's result.
            suites.setdefault(suite, {}).setdefault(best, []).append(
                ", ".join(names) if best == "failed" else names[0])
            for key in ("held-out", "skipped"):
                if key != best:
                    hidden.setdefault((suite, key), []).extend(
                        states.get(key, []))
            skipped_tests += len(states.get("skipped", []))
            if best == "pass" and "known" in states:
                elsewhere.setdefault(suite, []).append(
                    f"`{names[0]}` (known failure: "
                    + ", ".join(f"`{n}`" for n in sorted(states["known"]))
                    + ")")
    with open(absent_path, encoding="utf-8") as f:
        for line in f:
            if not line.strip():
                continue
            suite, reason, rom = line.rstrip("\n").split(" ", 2)
            if reason == "no-model":
                suites.setdefault(suite, {}).setdefault(
                    "no-model", []).append(rom)
            elif reason == "no-verdict":
                no_verdict.setdefault(suite, []).append(rom)
            else:
                sys.exit(f"{absent_path}: unknown reason in: {line}")

    out = ["## ROM suites", ""]
    out.append("| Suite | ROMs | " + " | ".join(t for _, t in COLUMNS) + " |")
    out.append("|---|" + "---:|" * (len(COLUMNS) + 1))
    for suite in sorted(suites):
        counts = [len(suites[suite].get(key, [])) for key, _ in COLUMNS]
        cells = [str(n) if n else "" for n in counts]
        out.append(f"| {suite} | {sum(counts)} | " + " | ".join(cells) + " |")
    out.append("")
    out.append("One row a suite, one count a ROM: the best result among "
               "the models it is run on. A ROM turns the job red only "
               "when a test of it leaves the result noted for it (FAILED).")
    titles = dict(COLUMNS)
    for suite in sorted(suites):
        for key in LISTED:
            names = suites[suite].get(key, [])
            if not names:
                continue
            out.append("")
            if key == "failed":
                out.append(f"**{suite}: {len(names)} FAILED**")
                out.append("")
                out.extend(f"- `{name}`" for name in sorted(names))
            else:
                out.append(f"<details><summary>{suite}: {len(names)} "
                           f"{titles[key].lower()}</summary>")
                out.append("")
                out.extend(f"- `{name}`" for name in sorted(names))
                out.append("")
                out.append("</details>")
    for suite in sorted(elsewhere):
        out.append("")
        out.append(f"<details><summary>{suite}: {len(elsewhere[suite])} "
                   "pass on one model and are a known failure on another"
                   "</summary>")
        out.append("")
        out.extend(f"- {line}" for line in sorted(elsewhere[suite]))
        out.append("")
        out.append("</details>")
    hidden_titles = {
        "held-out": "held-out tests, not run, of ROMs counted by another "
                    "of their tests",
        "skipped": "skipped tests of ROMs counted by another of their "
                   "tests",
    }
    for (suite, key), names in sorted(hidden.items()):
        if not names:
            continue
        out.append("")
        out.append(f"<details><summary>{suite}: {len(names)} "
                   f"{hidden_titles[key]}</summary>")
        out.append("")
        out.extend(f"- `{name}`" for name in sorted(names))
        out.append("")
        out.append("</details>")
    if no_verdict:
        out.append("")
        out.append("Not counted, since they are not tests with a result: "
                   + ", ".join(f"`{name}`"
                               for suite in sorted(no_verdict)
                               for name in sorted(no_verdict[suite])) + ".")
    print("\n".join(out))
    if skipped_tests:
        # Not a failure (AGENTS.md, rule 10), but the count is then not
        # the suite's: say so in the run.
        print(f"::warning::{skipped_tests} tests of the ROM suites were "
              "skipped: an asset could not be fetched", file=sys.stderr)
    return 1 if any(s.get("failed") for s in suites.values()) else 0


if __name__ == "__main__":
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    sys.exit(main(*sys.argv[1:]))
