#!/usr/bin/env python3
"""Runs the ROM reports of a built tree and writes them, a report a folder.

  rom_report.py --build <build directory> [--lists <directory>]
                [--out <directory>] [--report <id>]... [--jobs <n>]
                [--summary <file>] [--command <text>] [--revision <commit>]
                [--inventory <json> --junit <xml>]

A report is a curated list of rows (tests/roms/reports/<id>.toml, in the
order of reports.toml): each row is one ROM on one model, in a family, and
the report shows the rows the list names, in the list's order, never the
tests a build happens to register (maintainer's decisions, 2026-12-11). A
list says what is shown, not how a ROM is run: the detector, the reference
and the budget stay in the test lists (tests/roms/*.cmake), and a row finds
its tests in <build>/rom-tests.txt (cmake/GbRomTest.cmake, "ROM reports")
by its source, its path there and its model.

A list:

  [[family]]
  name = "cpu_instrs"              # the family column
  source = "game-boy-test-roms"    # the gb_rom_source() of its ROMs
  root = "blargg/cpu_instrs/"      # where the rows' paths start there
  model = "DMG-B"                  # of the rows that name no other
  whole = true                     # the list means every ROM under root
  rows = [
    "cpu_instrs.gb",
    { rom = "x.gb", model = "CGB-E", missing = "needs CGB (phase 15)" },
    { rom = "01-special.gb", path = "individual/01-special.gb" },
    { rom = "which.gb", kind = "info", info = "prints the model" },
  ]

A row is its ROM's name, or a table: rom, the name shown; path, the ROM's
path under root when it is not the name; model; test, the one test the row
shows when several run its ROM on its model (a ROM with a subtest a row, as
rtc3test; never with missing or kind = "info"); missing, why no test runs
it yet; info, a note always shown; kind = "info" for a ROM that is not a
test; disabled = true for a row kept in the list and left out of the report
(not run, not shown, not counted); comment, a note for whoever curates the
list, never shown. A model is written as it is called (DMG-0, DMG-B, DMG-C,
MGB, SGB, CGB-E, AGB-A...), and a ROM listed twice in a report shows its
model after its name.

A row has one of three states:

  pass  every test of it ran and gave the result its list expects: pass.
  fail  anything else that is a test: no test runs it yet (missing), a
        test is registered with the result it fails with (known failure),
        is pending, is held-out or of a later phase and not run, was
        skipped because an asset could not be fetched, or left the result
        noted for it (REGRESSION). The info column says which.
  info  not a test (kind = "info"): it cannot fail, so it counts with
        the rows that pass.

The count is the rows that do not fail (pass and info) over the rows
shown, as gb-cycle's reports count theirs, so that the two compare
figure by figure (maintainer's decision, 2026-12-12).

Each report is written to <out>/<id>/test-report.md and index.html, and
<out>/index.html lists them, each with its count, the share of its rows
that do not fail (rounded down, in bold at 100%) and the commit
--revision names (the published pages say which commit they show). The
summary, a table of the
reports with the rows that do not pass, goes to standard output and, with
--summary, is appended to that file (a GitHub job's summary).

Exit status: 0 when every row has the result noted for it, 1 when a test
left it (a regression), 2 on a usage error or a list that is wrong: an
unknown key or model, a row twice, a row with no test and no missing, a
row with missing that a test now runs, a ROM a verified source does not
hold, a ROM under a whole family's root that no row names; when the
tests could not be run; or when the script itself fails, so that 1 only
ever means a regression. With --inventory and --junit the tests are not
run: the two files are CTest's listing and results (the script's own
tests use them).

Python 3.9 or newer, standard library only: where tomllib is missing
(older than 3.11) the lists are read by parse_lists().
"""

import argparse
import html
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import traceback
import xml.etree.ElementTree as ET

try:
    import tomllib
except ModuleNotFoundError:  # Python older than 3.11: parse_lists() below
    tomllib = None

# The models a row may name: the core's (include/gb/gb.h) and those of the
# phases to come, written as the hardware is called.
MODELS = [
    "DMG-0", "DMG-B", "DMG-C", "MGB", "SGB", "SGB2",
    "CGB-0", "CGB-A", "CGB-B", "CGB-C", "CGB-D", "CGB-E", "AGB-A",
]
FAMILY_KEYS = {"name", "source", "root", "model", "whole", "rows"}
ROW_KEYS = {"rom", "path", "model", "test", "missing", "info", "kind",
            "disabled", "comment"}
EMOJI = {"pass": "✅", "fail": "❌", "info": "ℹ️"}
# CTest refuses a regular expression of more than about 30,000 characters.
REGEX_LIMIT = 8000


class ListSyntaxError(ValueError):
    """A list parse_lists() cannot read."""


_TOKEN = re.compile(r"""
    \s+ | \#[^\n]* | (?P<header>\[\[[A-Za-z_-]+\]\]) |
    (?P<string>"(?:[^"\\\n]|\\["\\])*") | (?P<word>[A-Za-z_-]+) |
    (?P<mark>[=,{}\[\]])""", re.VERBOSE)


def parse_lists(text):
    """Reads the part of TOML the lists use, where tomllib is missing.

    macOS's own Python is 3.9. Keys are bare; values are basic strings on
    one line, with only \\" and \\\\ escaped, true, false, arrays and
    inline tables; a table is an [[array of tables]] header. Anything else
    is refused, so a list both readers accept reads the same in both (the
    script's tests compare them on the repository's lists).
    """
    tokens = []
    position = 0
    while position < len(text):
        match = _TOKEN.match(text, position)
        if not match:
            line = text.count("\n", 0, position) + 1
            raise ListSyntaxError(f"line {line}: not the TOML the lists "
                                  "use (rom_report.py, parse_lists)")
        position = match.end()
        if match.lastgroup:
            tokens.append((match.lastgroup, match.group(match.lastgroup)))
    tokens.reverse()

    def take(kind=None, text=None):
        if not tokens:
            raise ListSyntaxError("the list ends in the middle of a value")
        token = tokens.pop()
        if (kind and token[0] != kind) or (text and token[1] != text):
            raise ListSyntaxError(f"unexpected {token[1]}")
        return token[1]

    def value():
        kind, word = tokens.pop() if tokens else ("end", "")
        if kind == "string":
            return re.sub(r"\\(.)", r"\1", word[1:-1])
        if kind == "word" and word in ("true", "false"):
            return word == "true"
        if word == "[":
            items = []
            while tokens and tokens[-1][1] != "]":
                items.append(value())
                if tokens and tokens[-1][1] == ",":
                    tokens.pop()
                elif not tokens or tokens[-1][1] != "]":
                    raise ListSyntaxError("an array wants , or ]")
            take("mark", "]")
            return items
        if word == "{":
            table = {}
            while True:
                pair(table)
                if take("mark") == "}":
                    return table
                if tokens and tokens[-1][1] == "}":
                    raise ListSyntaxError("an inline table ends with no ,")
        raise ListSyntaxError(f"unexpected {word or 'end of the list'}")

    def pair(table):
        key = take("word")
        take("mark", "=")
        if key in table:
            raise ListSyntaxError(f"{key} is given twice")
        table[key] = value()

    data = {}
    table = data
    while tokens:
        if tokens[-1][0] == "header":
            table = {}
            data.setdefault(tokens.pop()[1][2:-2], []).append(table)
        else:
            pair(table)
    return data


def read_toml(path):
    if tomllib:
        with open(path, "rb") as f:
            return tomllib.load(f)
    with open(path, encoding="utf-8") as f:
        try:
            return parse_lists(f.read())
        except ListSyntaxError as error:
            raise ListError(f"{path}: {error}") from error


class ListError(Exception):
    """A report list that is wrong."""


class ToolError(Exception):
    """The tests could not be run or read."""


def load_lists(directory, only=None):
    """Reads reports.toml and each report's list: [(id, [family])]."""
    index_path = os.path.join(directory, "reports.toml")
    index = read_toml(index_path)
    if set(index) != {"reports"} or not isinstance(index["reports"], list):
        raise ListError(f"{index_path}: expected reports = [\"<id>\", ...]")
    ids = index["reports"]
    for wanted in only or []:
        if wanted not in ids:
            raise ListError(f"there is no report {wanted} "
                            f"({', '.join(ids)})")
    reports = []
    for report_id in ids:
        if only and report_id not in only:
            continue
        path = os.path.join(directory, report_id + ".toml")
        data = read_toml(path)
        if set(data) != {"family"}:
            raise ListError(f"{path}: expected [[family]] tables only")
        families = [parse_family(path, table) for table in data["family"]]
        check_duplicates(path, families)
        reports.append((report_id, families))
    return reports


def parse_family(path, table):
    unknown = set(table) - FAMILY_KEYS
    if unknown:
        raise ListError(f"{path}: unknown key in a family: "
                        f"{', '.join(sorted(unknown))}")
    name = table.get("name")
    if not name or "rows" not in table:
        raise ListError(f"{path}: a family needs name and rows")
    family = {
        "name": name,
        "source": table.get("source"),
        "root": table.get("root", ""),
        "whole": table.get("whole", False),
        "rows": [],
        "disabled": [],
    }
    if family["whole"] and not family["source"]:
        raise ListError(f"{path}: family {name}: whole needs a source")
    default_model = table.get("model", "DMG-B")
    for entry in table["rows"]:
        if isinstance(entry, str):
            entry = {"rom": entry}
        unknown = set(entry) - ROW_KEYS
        if unknown or "rom" not in entry:
            raise ListError(f"{path}: family {name}: a row needs rom and "
                            f"takes {', '.join(sorted(ROW_KEYS))}: {entry}")
        row = {
            "rom": entry["rom"],
            "path": family["root"] + entry.get("path", entry["rom"]),
            "model": entry.get("model", default_model),
            "test": entry.get("test"),
            "missing": entry.get("missing"),
            "note": entry.get("info"),
            "kind": entry.get("kind", "test"),
        }
        if row["model"] not in MODELS:
            raise ListError(f"{path}: family {name}: {row['rom']}: "
                            f"'{row['model']}' is not a model "
                            f"({', '.join(MODELS)})")
        if row["kind"] not in ("test", "info"):
            raise ListError(f"{path}: family {name}: {row['rom']}: kind "
                            "is \"info\" or left out")
        if row["kind"] == "info" and row["missing"]:
            raise ListError(f"{path}: family {name}: {row['rom']}: a row "
                            "that is not a test takes info, not missing")
        if row["test"] and (row["missing"] or row["kind"] == "info"):
            raise ListError(f"{path}: family {name}: {row['rom']}: test "
                            "names a test that runs the row, so it goes "
                            "with neither missing nor kind = \"info\"")
        if entry.get("disabled", False) not in (True, False) or \
                not isinstance(entry.get("comment", ""), str):
            raise ListError(f"{path}: family {name}: {row['rom']}: "
                            "disabled is true or false, comment a text")
        # A disabled row stays in the list, as inventory, and out of the
        # report: it is not run, not shown and not counted.
        family["disabled" if entry.get("disabled") else "rows"].append(row)
    return family


def check_duplicates(path, families):
    """A ROM on a model, or a test of it, is one row of a report's family."""
    seen = set()
    named = set()
    for family in families:
        for row in family["rows"] + family["disabled"]:
            # A row with no test stands for every test of its ROM, so it
            # clashes with any other row of that ROM on that model.
            for key in ((family["name"], "rom", row["rom"], row["model"]),
                        (family["name"], "path", family["source"],
                         row["path"], row["model"])):
                if (*key, row["test"]) in seen or (*key, None) in seen \
                        or (row["test"] is None and key in named):
                    raise ListError(f"{path}: family {family['name']}: "
                                    f"{row['rom']} on {row['model']} is "
                                    "listed twice")
                seen.add((*key, row["test"]))
                named.add(key)


def load_tests(path):
    """<build>/rom-tests.txt: {(source, rom path, MODEL): [test]}."""
    tests = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line:
                name, source, rom, model = line.split("\t")
                tests.setdefault((source, rom, model.upper()),
                                 []).append(name)
    return tests


def match_rows(reports, tests, rom_dir=None):
    """Gives every row its tests, and checks the lists against them."""
    for report_id, families in reports:
        for family in families:
            source = family["source"]
            root = None
            if source and rom_dir:
                root = os.path.join(rom_dir, source)
                if not os.path.isdir(root):
                    root = None  # not fetched: nothing to check against
            for row in family["disabled"]:
                if root and family["whole"] and not os.path.isfile(
                        os.path.join(root, row["path"])):
                    raise ListError(f"{report_id}: family {family['name']}"
                                    f": {row['rom']}: {row['path']} is not "
                                    f"in the source {source}")
            for row in family["rows"]:
                where = f"{report_id}: family {family['name']}: {row['rom']}"
                row["tests"] = sorted(
                    tests.get((source, row["path"], row["model"]), []))
                if row["test"] and row["tests"]:
                    if row["test"] not in row["tests"]:
                        raise ListError(f"{where}: test = \"{row['test']}\""
                                        f" does not run it on {row['model']}"
                                        f" ({', '.join(row['tests'])})")
                    row["tests"] = [row["test"]]
                if row["kind"] == "info":
                    if row["tests"]:
                        raise ListError(f"{where} is listed as not a test "
                                        f"and {row['tests'][0]} runs it")
                elif row["tests"] and row["missing"]:
                    raise ListError(f"{where} has missing = "
                                    f"\"{row['missing']}\" and "
                                    f"{row['tests'][0]} runs it on "
                                    f"{row['model']}: the row drops "
                                    "missing")
                elif not row["tests"] and not row["missing"]:
                    raise ListError(f"{where}: no test runs it on "
                                    f"{row['model']}; say why with missing")
                # A path a verified source does not hold is a typo. A
                # family that is not whole may name ROMs gb-c does not
                # fetch, as rows with missing or that are not tests.
                lenient = (row["missing"] or row["kind"] == "info") \
                    and not family["whole"]
                if root and not row["tests"] and not lenient and \
                        not os.path.isfile(os.path.join(root, row["path"])):
                    raise ListError(f"{where}: {row['path']} is not in "
                                    f"the source {source}")


def unlisted_roms(families, rom_dir):
    """The ROMs under a whole family's root that no row of it names."""
    found = []
    listed = set()
    roots = []
    for family in families:
        for row in family["rows"] + family["disabled"]:
            listed.add((family["source"], row["path"]))
        if family["whole"] and (family["source"], family["root"]) \
                not in roots:
            roots.append((family["source"], family["root"]))
    for source, root in roots:
        base = os.path.join(rom_dir, source)
        top = os.path.join(base, root)
        for folder, _, files in os.walk(top if os.path.isdir(top)
                                        else os.path.dirname(top)):
            for name in files:
                path = os.path.relpath(os.path.join(folder, name),
                                       base).replace(os.sep, "/")
                if name.endswith((".gb", ".gbc")) and \
                        path.startswith(root) and \
                        (source, path) not in listed:
                    found.append(path)
    return sorted(found)


def load_inventory(path):
    """ctest --show-only=json-v1: {test: (labels, disabled)}."""
    with open(path, encoding="utf-8") as f:
        inventory = json.load(f)
    result = {}
    for test in inventory["tests"]:
        props = {p["name"]: p["value"] for p in test.get("properties", [])}
        result[test["name"]] = (props.get("LABELS", []),
                                bool(props.get("DISABLED", False)))
    return result


def load_junit(path):
    """ctest --output-junit: {test: "run" | "skipped" | another status}."""
    statuses = {}
    for case in ET.parse(path).getroot().iter("testcase"):
        status = case.get("status")
        # CTest writes notrun both for a test that returned its skip code
        # and for one it could not start; only the first is a skip.
        if status == "notrun":
            skipped = case.find("skipped")
            message = "" if skipped is None else skipped.get("message", "")
            if message.startswith("SKIP_RETURN_CODE="):
                status = "skipped"
        statuses[case.get("name")] = status
    return statuses


def judge(row, inventory, statuses):
    """Sets the row's state, its info and whether a test left its result."""
    notes = []
    row["regression"] = False
    row["skipped"] = False
    if row["kind"] == "info":
        state = "info"
    elif not row["tests"]:
        state = "fail"
        notes.append(row["missing"])
    else:
        reasons = []
        for test in row["tests"]:
            labels, disabled = inventory.get(test, ([], False))
            status = statuses.get(test)
            if disabled:
                reasons.append("held-out, not run" if "held-out" in labels
                               else "later phase, not run")
            elif status == "skipped":
                reasons.append("skipped")
            elif status != "run":
                # Failed, or selected and never run: not its noted result.
                row["regression"] = True
                reasons.append(f"REGRESSION: {test} left its noted result")
            elif "pending" in labels:
                reasons.append("pending")
            elif "known-failure" in labels:
                reasons.append("known failure")
        # A skipped test did not show its result, so its row is not
        # passed: the report's total is its list's, whatever was fetched.
        row["skipped"] = "skipped" in reasons
        reasons = ["skipped: an asset could not be fetched"
                   if r == "skipped" else r for r in reasons]
        state = "fail" if reasons else "pass"
        notes.extend(dict.fromkeys(reasons))
    if row["note"]:
        notes.append(row["note"])
    row["state"] = state
    row["info"] = "; ".join(notes)


def label_rows(families):
    """The name each row shows: its model after it when a ROM is twice."""
    count = {}
    for family in families:
        for row in family["rows"]:
            key = (family["name"], row["rom"])
            count[key] = count.get(key, 0) + 1
    for family in families:
        for row in family["rows"]:
            row["label"] = row["rom"]
            if count[(family["name"], row["rom"])] > 1:
                row["label"] += f" ({row['model']})"


def counts(families):
    rows = [row for family in families for row in family["rows"]]
    passed = sum(1 for row in rows if row["state"] == "pass")
    failed = sum(1 for row in rows if row["state"] == "fail")
    other = len(rows) - passed - failed
    return passed + other, len(rows), other


def percent(passed, total):
    """The share that does not fail, rounded down: 100% means every row."""
    return f"{passed * 100 // total}%" if total else "-"


def markdown_cell(text):
    return text.replace("\n", " ").replace("|", "\\|")


def render_markdown(report_id, families, command):
    passed, total, _ = counts(families)
    out = [f"# Test Report: {report_id} ({passed}/{total})", "",
           f"Command: `{command}`", "",
           "| family | rom | status | info |", "| --- | --- | --- | --- |"]
    for family in families:
        for row in family["rows"]:
            out.append(f"| {markdown_cell(family['name'])} "
                       f"| {markdown_cell(row['label'])} "
                       f"| {EMOJI[row['state']]} "
                       f"| {markdown_cell(row['info'])} |")
    return "\n".join(out) + "\n"


STYLE = """\
body { font-family: system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI",\
 sans-serif; margin: 2rem; color: #111; }
a { color: #0645ad; }
table { border-collapse: collapse; width: 100%; }
th, td { border: 1px solid #ccc; padding: .5rem; text-align: left; }
th { background: #f4f4f4; position: sticky; top: 0; }
code { background: #f4f4f4; padding: .1rem .25rem; }
.meta { color: #555; }
.status-pass { color: #12622a; }
.status-fail { color: #9f1d20; }
.status-info { color: #555; }
"""


def page(title, body):
    return ("<!doctype html>\n<html lang=\"en\">\n<head>\n"
            "<meta charset=\"utf-8\">\n<meta name=\"viewport\" "
            "content=\"width=device-width, initial-scale=1\">\n"
            f"<title>{html.escape(title)}</title>\n<style>\n{STYLE}</style>\n"
            f"</head>\n<body>\n{body}</body>\n</html>\n")


def render_html(report_id, families, command, revision=None):
    passed, total, _ = counts(families)
    name = html.escape(report_id)
    source = ""
    if revision:
        source = f" From <code>{html.escape(revision[:12])}</code>."
    body = [f"<h1>gb-c ROM report: {name}</h1>",
            f"<p class=\"meta\">Summary: <strong>{passed}/{total}</strong>. "
            f"Command: <code>{html.escape(command)}</code>.{source} "
            "<a href=\"../index.html\">All reports</a>.</p>",
            "<table>", "<thead>",
            "<tr><th>family</th><th>rom</th><th>status</th><th>info</th>"
            "</tr>", "</thead>", "<tbody>"]
    for family in families:
        for row in family["rows"]:
            body.append(
                f"<tr><td>{html.escape(family['name'])}</td>"
                f"<td>{html.escape(row['label'])}</td>"
                f"<td class=\"status-{row['state']}\">"
                f"{EMOJI[row['state']]}</td>"
                f"<td>{html.escape(row['info'])}</td></tr>")
    body += ["</tbody>", "</table>"]
    return page(f"gb-c ROM report - {report_id}", "\n".join(body) + "\n")


def render_index(reports, generated, revision=None, skipped=0):
    stamp = time.strftime("%Y-%m-%d %H:%M:%S UTC", time.gmtime(generated))
    source = ""
    if revision:
        source = f" from <code>{html.escape(revision[:12])}</code>"
    body = ["<h1>gb-c ROM reports</h1>",
            f"<p class=\"meta\">Generated {stamp}{source}. Counts are the "
            "rows that do not fail (pass and info) over the rows of the "
            "report.</p>",
            "<table>", "<thead>",
            "<tr><th>report</th><th>pass / total</th><th>%</th>"
            "<th>status</th></tr>",
            "</thead>", "<tbody>"]
    if skipped:
        body.insert(2, f"<p class=\"meta\">{skipped} rows were skipped in "
                    "this run, so they show as not passed: an asset could "
                    "not be fetched.</p>")
    for report_id, families in reports:
        passed, total, _ = counts(families)
        state = "pass" if total and passed == total else "fail"
        name = html.escape(report_id)
        share = percent(passed, total)
        if state == "pass":
            share = f"<strong>{share}</strong>"
        body.append(f"<tr><td><a href=\"{name}/index.html\">{name}</a></td>"
                    f"<td>{passed}/{total}</td>"
                    f"<td>{share}</td>"
                    f"<td class=\"status-{state}\">{EMOJI[state]}</td></tr>")
    body += ["</tbody>", "</table>"]
    return page("gb-c ROM reports", "\n".join(body) + "\n")


def render_summary(reports):
    """The table of the reports, and under it the rows that do not pass."""
    out = ["## ROM reports", "",
           "| Report | Pass + info | Total | Info | Disabled |",
           "|---|---:|---:|---:|---:|"]
    for report_id, families in reports:
        passed, total, other = counts(families)
        disabled = sum(len(family["disabled"]) for family in families)
        out.append(f"| {report_id} | {passed} | {total} "
                   f"| {other if other else ''} "
                   f"| {disabled if disabled else ''} |")
    out += ["", "One row a ROM on a model, as tests/roms/reports/ lists "
            "them. The job is red only when a test leaves the result noted "
            "for it (REGRESSION), never because a report is not passed "
            "whole."]
    for report_id, families in reports:
        rows = [(family["name"], row) for family in families
                for row in family["rows"]]
        regressions = [(f, r) for f, r in rows if r["regression"]]
        if regressions:
            out += ["", f"**{report_id}: {len(regressions)} REGRESSION**", ""]
            out += [f"- `{f}` `{r['label']}`: {r['info']}"
                    for f, r in regressions]
        failing = [(f, r) for f, r in rows
                   if r["state"] == "fail" and not r["regression"]]
        if failing:
            out += ["", f"<details><summary>{report_id}: {len(failing)} "
                    "rows do not pass</summary>", ""]
            # A row no test runs yet is counted with its reason; a row
            # with a test is named.
            waiting = {}
            for f, r in failing:
                if r["tests"]:
                    out.append(f"- `{f}` `{r['label']}`: {r['info']}")
                else:
                    waiting[r["info"]] = waiting.get(r["info"], 0) + 1
            out += [f"- {n} with no test yet: {reason}"
                    for reason, n in waiting.items()]
            out += ["", "</details>"]
    return "\n".join(out) + "\n"


def run_tests(build, names, jobs, work):
    """Runs the tests with CTest: its listing and their results."""
    listing = os.path.join(work, "inventory.json")
    with open(listing, "w", encoding="utf-8") as f:
        listed = subprocess.run(["ctest", "--test-dir", build,
                                 "--show-only=json-v1"], stdout=f,
                                check=False)
    if listed.returncode != 0:
        raise ToolError("ctest could not list the build's tests")
    statuses = {}
    chunk = []
    chunks = [chunk]
    for name in sorted(names):
        escaped = re.escape(name)
        if chunk and sum(len(n) + 1 for n in chunk) + len(escaped) \
                > REGEX_LIMIT:
            chunk = []
            chunks.append(chunk)
        chunk.append(escaped)
    for number, chunk in enumerate(chunks):
        if not chunk:
            continue
        junit = os.path.join(work, f"junit-{number}.xml")
        # CTest's own status is not used: the rows decide, from each
        # test's result.
        subprocess.run(["ctest", "--test-dir", build, "-j", str(jobs),
                        "-R", "^(" + "|".join(chunk) + ")$",
                        "--output-junit", junit],
                       stdout=subprocess.DEVNULL, check=False)
        if not os.path.isfile(junit):
            raise ToolError("ctest wrote no results")
        statuses.update(load_junit(junit))
    return load_inventory(listing), statuses


def cache_value(build, name):
    with open(os.path.join(build, "CMakeCache.txt"), encoding="utf-8") as f:
        for line in f:
            if line.startswith(name + ":"):
                return line.split("=", 1)[1].strip()
    return None


def main(argv):
    try:
        return run(argv)
    except Exception:
        # A fault of the script is not a regression: 1 is kept for a test
        # that left its result, and the pages workflow publishes on 1.
        traceback.print_exc()
        return 2


def run(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    parser = argparse.ArgumentParser(description="Writes the ROM reports.")
    parser.add_argument("--build", required=True)
    parser.add_argument("--lists",
                        default=os.path.join(repo, "tests", "roms",
                                             "reports"))
    parser.add_argument("--out", default=os.path.join(repo, "reports"))
    parser.add_argument("--report", action="append")
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    parser.add_argument("--summary")
    parser.add_argument("--command", default="make rom-report")
    parser.add_argument("--revision")
    parser.add_argument("--inventory")
    parser.add_argument("--junit")
    args = parser.parse_args(argv)
    tests_path = os.path.join(args.build, "rom-tests.txt")
    if not os.path.isfile(tests_path):
        print(f"rom_report.py: {tests_path} is missing: configure the "
              "build first", file=sys.stderr)
        return 2
    rom_dir = cache_value(args.build, "GB_ROM_DIR")
    try:
        reports = load_lists(args.lists, args.report)
        match_rows(reports, load_tests(tests_path), rom_dir)
    except (ListError, OSError, ValueError) as error:
        print(f"rom_report.py: {error}", file=sys.stderr)
        return 2

    # A whole family names every ROM under its root: one in no row is a
    # list that fell behind its source.
    if rom_dir:
        for report_id, families in reports:
            stray = unlisted_roms(families, rom_dir)
            if stray:
                print(f"rom_report.py: {report_id}: no row names "
                      f"{', '.join(stray)}: a whole family lists every "
                      "ROM under its root, as a row with kind = \"info\" "
                      "when it is not a test", file=sys.stderr)
                return 2

    names = {test for _, families in reports for family in families
             for row in family["rows"] for test in row["tests"]}
    if args.inventory and args.junit:
        inventory = load_inventory(args.inventory)
        statuses = load_junit(args.junit)
    else:
        try:
            with tempfile.TemporaryDirectory() as work:
                inventory, statuses = run_tests(args.build, names,
                                                args.jobs, work)
        except (ToolError, OSError, ET.ParseError) as error:
            # Not a regression: 1 is kept for a test that left its result.
            print(f"rom_report.py: {error}", file=sys.stderr)
            return 2

    skipped = 0
    regression = False
    pages = []
    for report_id, families in reports:
        label_rows(families)
        for family in families:
            for row in family["rows"]:
                judge(row, inventory, statuses)
                regression = regression or row["regression"]
                skipped += row["skipped"]
        command = args.command
        if args.command == "make rom-report":
            command += f" REPORT={report_id}"
        folder = os.path.join(args.out, report_id)
        # Each page is whole before its file is opened: a fault leaves
        # no empty page behind.
        pages.append((os.path.join(folder, "test-report.md"),
                      render_markdown(report_id, families, command)))
        pages.append((os.path.join(folder, "index.html"),
                      render_html(report_id, families, command,
                                  args.revision)))
    if not args.report:
        # The index lists every report, so only a whole run writes it.
        pages.append((os.path.join(args.out, "index.html"),
                      render_index(reports, time.time(), args.revision,
                                   skipped)))
    for path, text in pages:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        if path.endswith(".md"):
            print(f"wrote {path}", file=sys.stderr)
    summary = render_summary(reports)
    print(summary, end="")
    if args.summary:
        with open(args.summary, "a", encoding="utf-8") as f:
            f.write(summary)
    if skipped:
        # Not a failure (AGENTS.md, rule 10), but the count is then not
        # the report's: say so in the run.
        print(f"::warning::{skipped} rows of the ROM reports were skipped: "
              "an asset could not be fetched", file=sys.stderr)
    return 1 if regression else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
