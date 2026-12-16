#!/usr/bin/env python3
"""The line budgets of AGENTS.md, rule 7, and the check that keeps them.

  python3 tools/checks/line_budgets.py [--root DIR]

The table below is the only place the figures live: AGENTS.md states the
rule and points here. A line is a physical line, as `wc -l` counts them,
and each unit's header counts with its .c file (AGENTS.md, rule 7).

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
from typing import Dict, List, NamedTuple, Tuple


class Row(NamedTuple):
    name: str
    limit: int
    # Paths relative to the repository's root, fnmatch patterns ("*" also
    # crosses "/"). A file a later pattern of "exclude" matches is left out.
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


CORE = "src/core/"
CART = "src/core/cart/"
SGB = "src/sgb/"
SDL3 = "src/frontends/sdl3/"


def unit(path: str) -> Tuple[str, ...]:
    """A unit: path.c with its header path.h."""
    return (path + ".c", path + ".h")


# The rows, in AGENTS.md's order. How each figure was set is in
# docs/ROADMAP-closed.md, "How the line budgets were set".
ROWS: Tuple[Row, ...] = (
    Row("CPU", 2000, unit(CORE + "cpu")),
    Row("PPU", 4000, unit(CORE + "ppu")),
    Row("APU", 2500, unit(CORE + "apu")),
    Row("Timer + interrupts", 500, unit(CORE + "timer")),
    Row("DMA (OAM + HDMA)", 600, unit(CORE + "dma")),
    Row("Joypad", 250, unit(CORE + "joypad")),
    Row("Serial port", 500, unit(CORE + "serial"),
        source="the link port from phase 14"),
    Row("Bus + memory map (without the cartridge)", 1000,
        unit(CORE + "bus")),
    Row("OAM corruption bug", 400, unit(CORE + "oam_bug"),
        source="docs/research/phase-12.md, D22"),
    Row("Cartridge loader", 500, unit(CART + "cart"),
        source="docs/research/phase-10.md, D8, D17"),
    Row("Board detection", 250, unit(CART + "board"),
        source="docs/research/phase-10.md, D9"),
    Row("Each mapper file", 350, (CART + "*.c", CART + "*.h"),
        exclude=unit(CART + "cart") + unit(CART + "board"),
        per_file=True, source="docs/research/phase-10.md, D8, D16, D17"),
    Row("Save states", 600, (CORE + "state.c",),
        source="ROADMAP, phase 11"),
    Row("CGB system registers", 400, unit(CORE + "cgb"), planned=True,
        source="docs/research/phase-15.md, D8, D24"),
    Row("CGB save state", 300, (CORE + "state_cgb.c",), planned=True,
        source="docs/research/phase-15.md, D23; the dossier's estimate,"
        " confirmed when its step starts"),
    Row("Audio output module", 600,
        ("src/audio/*.c", "src/audio/*.h", "include/gb/gb_audio.h"),
        source="docs/research/phase-8.md, D28"),
    Row("Persistence codecs", 300,
        ("src/persist/codec.c", "src/persist/sha256.c"),
        source="docs/research/persistence-layer.md"),
    Row("Persistence files", 300, ("src/persist/file.c",),
        source="docs/research/persistence-layer.md"),
    Row("Super Game Boy library", 900,
        (SGB + "*.c", SGB + "*.h", "include/gb/gb_sgb.h"),
        exclude=(SGB + "state.c",) + unit(SGB + "default_border")
        + unit(SGB + "start") + (SGB + "start_logo.c",),
        source="docs/research/phase-13.md, D16, D18"),
    Row("Super Game Boy library's save state", 150, (SGB + "state.c",),
        source="docs/research/phase-13.md, D33"),
    Row("Super Game Boy library's default border", 300,
        unit(SGB + "default_border"),
        source="docs/research/phase-13.md, D37"),
    Row("Super Game Boy library's start", 300, unit(SGB + "start"),
        source="docs/research/sgb-start.md, D2"),
    Row("Super Game Boy library's start logo", 250,
        (SGB + "start_logo.c",), source="docs/research/sgb-start.md, D2"),
    Row("Link library", 400,
        ("src/link/*.c", "src/link/*.h", "include/gb/gb_link.h"),
        source="docs/research/phase-14.md, D6, D13"),
    Row("SDL3 frontend", 7000, (SDL3 + "*.c", SDL3 + "*.h"),
        exclude=(SDL3 + "headless.c",) + unit(SDL3 + "loop/pair"),
        strict=False, source="docs/research/phase-13.md, D36"),
    Row("Headless mode", 1200, (SDL3 + "headless.c",), strict=False,
        source="docs/research/phase-14.md, the addendum of D12"),
    Row("Linked pair", 500, unit(SDL3 + "loop/pair"), strict=False,
        source="docs/research/phase-14.md, the addendum of D12"),
)

# The files that count towards no row (AGENTS.md, rule 7): core.h, which
# assembles gb_core_t from the units' headers, gb.c, the public API's glue,
# power_on.h, the power-on RAM's seed, and the public headers that are the
# API itself rather than one library's.
NO_ROW: Tuple[str, ...] = (
    CORE + "core.h",
    CORE + "gb.c",
    CORE + "power_on.h",
    "include/gb/gb.h",
    "include/gb/gb_persist.h",
)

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
                          "own (tools/checks/line_budgets.py)")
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
    args = parser.parse_args(argv)
    paths = [p for p in tracked_files(args.root) if is_c(p)]
    lines = {p: count_lines(os.path.join(args.root, p)) for p in paths}
    result = check(ROWS, NO_ROW, lines)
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
