#!/usr/bin/env python3
"""Tests of line_budgets.py, with no build behind them.

  python3 tools/checks/test_checks.py

Each case gives the check a few files by hand and looks at what it
finds; the last one runs the script on the repository itself, which must
be clean.
"""

import os
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import line_budgets as lb  # noqa: E402  pylint: disable=wrong-import-position

ROWS = (
    lb.Row("CPU", 10, lb.unit("src/core/cpu")),
    lb.Row("Mappers", 5, ("src/core/cart/*.c", "src/core/cart/*.h"),
           exclude=lb.unit("src/core/cart/cart"), per_file=True),
    lb.Row("Loader", 8, lb.unit("src/core/cart/cart")),
    lb.Row("Later", 4, ("src/core/later.c",), planned=True),
    lb.Row("Player", 3, ("src/frontends/*.c",), strict=False),
)
NO_ROW = ("src/core/core.h",)
CLEAN = {
    "src/core/cpu.c": 6, "src/core/cpu.h": 4,
    "src/core/cart/mbc1.c": 3, "src/core/cart/mbc1.h": 2,
    "src/core/cart/mbc2.c": 5,
    "src/core/cart/cart.c": 7, "src/core/cart/cart.h": 1,
    "src/core/core.h": 900,
    "src/frontends/main.c": 3,
    "tests/unit/test_cpu.c": 5000,
    "src/core/sources.mk": 5000,
}


def budgets(changes=None):
    files = dict(CLEAN)
    for path, n in (changes or {}).items():
        if n is None:
            files.pop(path, None)
        else:
            files[path] = n
    return lb.check(ROWS, NO_ROW, files)


class LineBudgets(unittest.TestCase):
    def test_clean_tree(self):
        result = budgets()
        self.assertEqual(result.errors, [])
        self.assertEqual(result.over_indicative, [])
        counts = {label: n for _, label, n in result.counts}
        # The header counts with its .c file, at the figure exactly.
        self.assertEqual(counts["CPU"], 10)
        # Per file: each mapper with its own header, never the total.
        self.assertEqual(counts["src/core/cart/mbc1.c"], 5)
        self.assertEqual(counts["src/core/cart/mbc2.c"], 5)
        self.assertEqual(counts["Loader"], 8)
        self.assertEqual(counts["Later"], 0)

    def test_header_over_a_strict_row(self):
        result = budgets({"src/core/cpu.h": 5})
        self.assertEqual(len(result.errors), 1)
        self.assertIn("CPU: 11 lines, over its 10", result.errors[0])

    def test_one_mapper_over(self):
        result = budgets({"src/core/cart/mbc1.h": 3})
        self.assertEqual(len(result.errors), 1)
        self.assertIn("mbc1.c: 6 lines", result.errors[0])

    def test_indicative_row_only_reports(self):
        result = budgets({"src/frontends/main.c": 4})
        self.assertEqual(result.errors, [])
        self.assertEqual(len(result.over_indicative), 1)

    def test_new_unit_needs_a_row(self):
        result = budgets({"src/core/cgb.c": 1})
        self.assertEqual(len(result.errors), 1)
        self.assertIn("src/core/cgb.c: in no row", result.errors[0])

    def test_new_header_outside_src_is_ignored(self):
        self.assertEqual(budgets({"tests/unit/new.h": 1}).errors, [])

    def test_row_with_no_file(self):
        result = budgets({"src/core/cpu.c": None,
                          "src/core/cpu.h": None})
        self.assertEqual(len(result.errors), 1)
        self.assertIn("CPU: matches no file", result.errors[0])

    def test_planned_row_once_built(self):
        result = budgets({"src/core/later.c": 5})
        self.assertEqual(len(result.errors), 1)
        self.assertIn("Later: 5 lines, over its 4", result.errors[0])

    def test_file_in_two_rows(self):
        rows = ROWS + (lb.Row("Again", 99, ("src/core/cpu.c",)),)
        result = lb.check(rows, NO_ROW, dict(CLEAN))
        self.assertEqual(len(result.errors), 1)
        self.assertIn("in two rows", result.errors[0])

    def test_no_row_file_in_a_row(self):
        result = lb.check(ROWS, NO_ROW + ("src/core/cpu.h",), dict(CLEAN))
        self.assertEqual(len(result.errors), 1)
        self.assertIn("counts towards no row", result.errors[0])


class Repository(unittest.TestCase):
    """The script on the tree as it is: it must keep its budgets."""

    def run_script(self, name):
        return subprocess.run([sys.executable, os.path.join(HERE, name),
                               "--root", ROOT], capture_output=True,
                              text=True, check=False,
                              env={**os.environ, "GITHUB_STEP_SUMMARY": ""})

    def test_line_budgets(self):
        result = self.run_script("line_budgets.py")
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
