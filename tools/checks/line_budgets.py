#!/usr/bin/env python3
"""The line budgets of AGENTS.md, rule 7, and the check that keeps them.

  python3 tools/checks/line_budgets.py [--root DIR]

The figures live in line_budgets.toml, beside this script, so that a new
figure shows in a pull request as a change of data: AGENTS.md states the
rule and points there. A line is a physical line, as `wc -l` counts them,
and each unit's header counts with its .c file (AGENTS.md, rule 7). Needs
Python 3.11 or later (tomllib).

The check fails (exit 1) when
  - a strict row is over its figure: the work stops for a design review;
  - a C source or header under src/ or include/ belongs to no row and is
    not one of the files that count towards none: a new unit needs a row;
  - a file belongs to two rows;
  - a row, other than one still planned, matches no file.
An indicative row over its figure is reported and does not fail: the
maintainer sets the figure again when its phase closes.

It prints one line per row, and writes the same table as Markdown to the
file GITHUB_STEP_SUMMARY names, when it is set.
"""

import argparse
import fnmatch
import os
import subprocess
import sys
import tomllib
from typing import Dict, List, NamedTuple, Tuple


class Row(NamedTuple):
    name: str
    limit: int
    # Paths relative to the repository's root, fnmatch patterns ("*" also
    # crosses "/"). A file a pattern of "exclude" matches is left out.
    files: Tuple[str, ...]
    exclude: Tuple[str, ...] = ()
    # Strict rows stop the work; the others are indicative.
    strict: bool = True
    # The figure applies to each .c file with its header, not to the total.
    per_file: bool = False
    # A row whose files do not exist yet (its step has not started).
    planned: bool = False
    # Where the figure was decided.
    source: str = ""


# The type of each key of a row in the table.
KINDS = {"name": str, "limit": int, "files": list, "exclude": list,
         "strict": bool, "per_file": bool, "planned": bool, "source": str}

TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                     "line_budgets.toml")


def load(path: str) -> Tuple[Tuple[Row, ...], Tuple[str, ...]]:
    """The rows and the files that count towards no row, from the table."""
    with open(path, "rb") as f:
        data = tomllib.load(f)
    rows = []
    for r in data["row"]:
        where = f"{path}: row {r.get('name')!r}"
        unknown = set(r) - set(KINDS)
        if unknown:
            raise ValueError(f"{where}: unknown key(s) {sorted(unknown)}")
        for key in ("name", "limit", "files"):
            if key not in r:
                raise ValueError(f"{where}: no {key!r}")
        for key, value in r.items():
            kind = KINDS[key]
            ok = isinstance(value, kind) and not (
                kind is int and isinstance(value, bool))
            if kind is list:
                ok = ok and all(isinstance(v, str) for v in value)
            if not ok:
                raise ValueError(f"{where}: {key!r} must be "
                                 f"{kind.__name__}, not {value!r}")
        rows.append(Row(**{k: tuple(v) if isinstance(v, list) else v
                           for k, v in r.items()}))
    no_row = data.get("no_row", [])
    if not (isinstance(no_row, list)
            and all(isinstance(v, str) for v in no_row)):
        raise ValueError(f"{path}: no_row must be a list of paths")
    return tuple(rows), tuple(no_row)


# The C files the check looks at: every one under these folders.
SCOPE: Tuple[str, ...] = ("src/", "include/")


def is_c(path: str) -> bool:
    return path.endswith(".c") or path.endswith(".h")


def matches(path: str, patterns: Tuple[str, ...]) -> bool:
    return any(fnmatch.fnmatchcase(path, p) for p in patterns)


class Result(NamedTuple):
    # (row, label, lines) for each row, or each file of a per-file row.
    counts: List[Tuple[Row, str, int]]
    errors: List[str]
    over_indicative: List[str]


def check(rows: Tuple[Row, ...], no_row: Tuple[str, ...],
          lines: Dict[str, int]) -> Result:
    """Checks the files in `lines` (path -> line count) against the rows."""
    owner: Dict[str, str] = {}
    counts: List[Tuple[Row, str, int]] = []
    errors: List[str] = []
    over: List[str] = []
    files = sorted(p for p in lines if is_c(p) and p.startswith(SCOPE))
    for row in rows:
        mine = [p for p in files
                if matches(p, row.files) and not matches(p, row.exclude)]
        for p in mine:
            if p in owner:
                errors.append(f"{p}: in two rows, {owner[p]!r} and "
                              f"{row.name!r}")
            owner[p] = row.name
        if not mine:
            if not row.planned:
                errors.append(f"{row.name}: matches no file; a row that "
                              "is gone leaves the table too")
            counts.append((row, row.name, 0))
            continue
        if row.per_file:
            groups: Dict[str, int] = {}
            for p in mine:
                stem = p[:-2]
                groups[stem] = groups.get(stem, 0) + lines[p]
            parts = [(stem + ".c", n) for stem, n in sorted(groups.items())]
        else:
            parts = [(row.name, sum(lines[p] for p in mine))]
        for label, n in parts:
            counts.append((row, label, n))
            if n <= row.limit:
                continue
            what = f"{label}: {n} lines, over its {row.limit}"
            if row.strict:
                errors.append(what + " (strict: stop for a design review)")
            else:
                over.append(what + " (indicative: report it when the "
                            "phase closes)")
    for p in files:
        if p not in owner and p not in no_row:
            errors.append(f"{p}: in no row; a new unit needs a row of its "
                          "own (tools/checks/line_budgets.toml)")
    for p in no_row:
        if p in owner:
            errors.append(f"{p}: counts towards no row but is in "
                          f"{owner[p]!r}")
    return Result(counts, errors, over)


def count_lines(path: str) -> int:
    with open(path, "rb") as f:
        return f.read().count(b"\n")


def tracked_files(root: str) -> List[str]:
    out = subprocess.run(["git", "ls-files", "-z", "--", *SCOPE], cwd=root,
                         check=True, capture_output=True).stdout
    return [p for p in out.decode().split("\0") if p]


def render(result: Result) -> Tuple[List[str], List[str]]:
    text: List[str] = []
    md = ["| Row | Lines | Budget | |", "|---|---:|---:|---|"]
    for row, label, n in result.counts:
        kind = "strict" if row.strict else "indicative"
        if row.planned and n == 0:
            state = "planned"
        elif n > row.limit:
            state = "OVER"
        else:
            state = f"{row.limit - n} left"
        text.append(f"{label:<44} {n:>5} / {row.limit:>5} {kind:<10} "
                    f"{state}")
        md.append(f"| {label} | {n} | {row.limit} ({kind}) | {state} |")
    return text, md


def main(argv: List[str]) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--root", default=".",
                        help="the repository's root (default: .)")
    parser.add_argument("--table", default=TABLE,
                        help="the budgets (default: line_budgets.toml "
                        "beside this script)")
    args = parser.parse_args(argv)
    rows, no_row = load(args.table)
    paths = [p for p in tracked_files(args.root) if is_c(p)]
    lines = {p: count_lines(os.path.join(args.root, p)) for p in paths}
    result = check(rows, no_row, lines)
    text, md = render(result)
    print("\n".join(text))
    for line in result.over_indicative:
        print("note: " + line)
    for line in result.errors:
        print("error: " + line, file=sys.stderr)
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a", encoding="utf-8") as f:
            f.write("## Line budgets (AGENTS.md, rule 7)\n\n")
            f.write("\n".join(md) + "\n\n")
            for line in result.over_indicative + result.errors:
                f.write(f"- {line}\n")
    return 1 if result.errors else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
