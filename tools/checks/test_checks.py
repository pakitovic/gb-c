#!/usr/bin/env python3
"""Tests of line_budgets.py and code_rules.py, with no build behind them.

  python3 tools/checks/test_checks.py

Each case gives the checks a few files by hand and looks at what they
find; the last ones run both scripts on the repository itself, which must
be clean.
"""

import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import code_rules  # noqa: E402  pylint: disable=wrong-import-position
import line_budgets as lb  # noqa: E402  pylint: disable=wrong-import-position

ROWS = (
    lb.Row("CPU", 10, ("src/core/cpu.c", "src/core/cpu.h")),
    lb.Row("Mappers", 5, ("src/core/cart/*.c", "src/core/cart/*.h"),
           exclude=("src/core/cart/cart.c", "src/core/cart/cart.h"),
           per_file=True),
    lb.Row("Loader", 8, ("src/core/cart/cart.c", "src/core/cart/cart.h")),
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

    def test_table_loads(self):
        rows, no_row = lb.load(lb.TABLE)
        names = [r.name for r in rows]
        self.assertEqual(len(names), len(set(names)))
        self.assertIn("src/core/core.h", no_row)
        cpu = rows[names.index("CPU")]
        self.assertEqual(cpu.files, ("src/core/cpu.c", "src/core/cpu.h"))
        self.assertTrue(cpu.strict)

    def test_table_refuses_an_unknown_key(self):
        with tempfile.NamedTemporaryFile("w", suffix=".toml",
                                         delete=False) as f:
            f.write('[[row]]\nname = "CPU"\nlimit = 1\n'
                    'files = ["a.c"]\nstrikt = false\n')
        try:
            with self.assertRaises(ValueError):
                lb.load(f.name)
        finally:
            os.unlink(f.name)


def rules(path, text):
    return [(f.rule, f.line) for f in code_rules.check_file(path, text)]


class CodeRules(unittest.TestCase):
    def test_comments_and_strings_do_not_count(self):
        text = ('/* malloc(n), typeof(x), ({ 1; }), *(uint16_t *)p */\n'
                'static const char s[] = "free(p) __attribute__";\n'
                "// static int counter;\n")
        self.assertEqual(rules("src/core/a.c", text), [])

    def test_gnu_extensions(self):
        self.assertEqual(rules("src/sgb/a.c", "int x = ({ 1; });\n"),
                         [("portability", 1)])
        self.assertEqual(rules("include/gb/a.h", "typeof(1) y;\n"),
                         [("portability", 1)])
        self.assertEqual(
            rules("src/frontends/a.c",
                  "void f(void) __attribute__((noreturn));\n"),
            [("portability", 1)])
        guarded = ("#ifdef __GNUC__\n"
                   "#define NORETURN __attribute__((noreturn))\n"
                   "#else\n#define NORETURN\n#endif\n")
        self.assertEqual(rules("src/frontends/a.c", guarded), [])
        # tools/ may use what its dependencies need (rule 9).
        self.assertEqual(rules("tools/x/a.c", "typeof(1) y;\n"), [])

    def test_type_punned_load(self):
        self.assertEqual(
            rules("src/core/a.c",
                  "void f(uint8_t *p) { (void)*(const uint16_t *)p; }\n"),
            [("endianness", 1)])
        self.assertEqual(rules("src/core/a.c",
                               "void f(int *p) { int x = *p * (2); }\n"), [])

    def test_malloc_only_in_the_core(self):
        text = "void f(void) { void *p = malloc(4); free(p); }\n"
        self.assertEqual(rules("src/core/a.c", text),
                         [("malloc", 1), ("malloc", 1)])
        self.assertEqual(rules("src/frontends/a.c", text), [])
        # A member that happens to be called free is not the function.
        self.assertEqual(rules("src/core/a.c", "int is_free(int x);\n"), [])

    def test_platform_headers(self):
        text = ('#include <stdint.h>\n#include <string.h>\n'
                '#include "cpu.h"\n#include <stdio.h>\n#include <time.h>\n')
        self.assertEqual(rules("src/core/a.c", text),
                         [("platform", 4), ("platform", 5)])
        self.assertEqual(rules("src/frontends/a.c", text), [])

    def test_global_state(self):
        text = ("typedef struct gb_cpu {\n    uint8_t a;\n} gb_cpu;\n"
                "struct tag { int x; };\n"
                "enum { A, B };\n"
                "static const uint8_t table[2] = {1, 2};\n"
                "_Static_assert(sizeof(int) >= 2, \"int\");\n"
                "uint8_t f(gb_cpu *c);\n"
                "static uint8_t g(gb_cpu *c)\n{\n    return c->a;\n}\n"
                "static uint8_t counter;\n"
                "int seen = 0;\n"
                "void (*hook)(void);\n"
                "void h(void)\n{\n    static int calls;\n"
                "    static const int k = 1;\n    (void)k;\n}\n")
        self.assertEqual(rules("src/core/a.c", text),
                         [("global-state", 13), ("global-state", 14),
                          ("global-state", 15), ("global-state", 18)])
        self.assertEqual(rules("src/sgb/a.c", text), [])

    def test_hacks_behind_the_switch(self):
        inside = ("#ifdef GB_HACKS\n/* HACK: H1 */\n#endif\n"
                  "#if defined(GB_HACKS) && 1\n/* HACK: H2 */\n#endif\n"
                  "#ifdef GB_HACKS\n#if X\n/* HACK: nested */\n#endif\n"
                  "#endif\n")
        self.assertEqual(rules("src/core/a.c", inside), [])
        outside = ("/* HACK: bare */\n"
                   "#ifdef GB_HACKS\n#else\n/* HACK: else */\n#endif\n"
                   "#ifndef GB_HACKS\n/* HACK: ifndef */\n#endif\n")
        self.assertEqual(rules("src/frontends/a.c", outside),
                         [("hacks", 1), ("hacks", 4), ("hacks", 7)])

    def test_allow_comment(self):
        text = "static int x; /* gb-rules: allow global-state: reason */\n"
        self.assertEqual(rules("src/core/a.c", text), [])
        text = "static int x; /* gb-rules: allow malloc: wrong rule */\n"
        self.assertEqual(rules("src/core/a.c", text), [("global-state", 1)])


class Repository(unittest.TestCase):
    """Both scripts on the tree as it is: it must keep its rules."""

    def run_script(self, name):
        return subprocess.run([sys.executable, os.path.join(HERE, name),
                               "--root", ROOT], capture_output=True,
                              text=True, check=False,
                              env={**os.environ, "GITHUB_STEP_SUMMARY": ""})

    def test_line_budgets(self):
        result = self.run_script("line_budgets.py")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_code_rules(self):
        result = self.run_script("code_rules.py")
        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
