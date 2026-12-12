#!/usr/bin/env python3
"""Tests of rom_report.py, with no build behind them.

  python3 tools/rom-report/test_rom_report.py

Each case writes a build folder by hand (rom-tests.txt, a cache, the ROMs
of a source), the lists, and CTest's listing and results as files, and
runs the script with --inventory and --junit.
"""

import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rom_report  # noqa: E402  pylint: disable=wrong-import-position

LIST = """
[[family]]
name = "alpha"
source = "src"
root = "a/"
whole = true
rows = [
  "pass.gb",
  { rom = "pass.gb", model = "MGB" },
  { rom = "known.gb", info = "a note" },
  "pending.gb",
  "held.gb",
  { rom = "cgb.gb", model = "CGB-E", missing = "needs the CGB" },
  { rom = "shown.gb", path = "sub/real name.gb" },
  { rom = "extra.gbc", kind = "info", info = "a tool" },
  { rom = "off.gb", disabled = true, comment = "kept as inventory" },
]

[[family]]
name = "beta"
source = "other"
model = "DMG-C"
rows = [
  "skip.gb",
  { rom = "which.gb", kind = "info", info = "prints the model" },
  { rom = "far.gb", model = "SGB", missing = "needs the SGB" },
]
"""

# test, source, path, model, labels, disabled, status
TESTS = [
    ("t-pass", "src", "a/pass.gb", "dmg-b", [], False, "run"),
    ("t-pass-hashes", "src", "a/pass.gb", "dmg-b", [], False, "run"),
    ("t-pass@mgb", "src", "a/pass.gb", "mgb", [], False, "run"),
    ("t-known", "src", "a/known.gb", "dmg-b", ["known-failure"], False,
     "run"),
    ("t-pending", "src", "a/pending.gb", "dmg-b", ["pending"], False,
     "run"),
    ("t-held", "src", "a/held.gb", "dmg-b", ["held-out"], True, None),
    ("t-shown", "src", "a/sub/real name.gb", "dmg-b", [], False, "run"),
    ("t-skip@dmg-c", "other", "skip.gb", "dmg-c", [], False, "skipped"),
    ("t-off", "src", "a/off.gb", "dmg-b", [], False, "fail"),
    ("t-elsewhere", "src", "z/elsewhere.gb", "dmg-b", [], False, "run"),
]


class Bench:
    """A build folder, lists and CTest files written by hand."""

    def __init__(self, folder, lists=LIST, tests=None, ids=("one",)):
        self.folder = folder
        self.build = os.path.join(folder, "build")
        self.lists = os.path.join(folder, "lists")
        self.out = os.path.join(folder, "reports")
        self.tests = list(TESTS if tests is None else tests)
        roms = os.path.join(self.build, "roms")
        for path in ("a/pass.gb", "a/known.gb", "a/pending.gb",
                     "a/held.gb", "a/cgb.gb", "a/sub/real name.gb",
                     "a/extra.gbc", "a/off.gb", "a/readme.txt",
                     "z/elsewhere.gb"):
            full = os.path.join(roms, "src", path)
            os.makedirs(os.path.dirname(full), exist_ok=True)
            open(full, "w", encoding="utf-8").close()
        with open(os.path.join(self.build, "CMakeCache.txt"), "w",
                  encoding="utf-8") as f:
            f.write(f"GB_ROM_DIR:PATH={roms}\n")
        os.makedirs(self.lists)
        with open(os.path.join(self.lists, "reports.toml"), "w",
                  encoding="utf-8") as f:
            f.write("reports = [" + ", ".join(f'"{i}"' for i in ids) + "]\n")
        for report_id in ids:
            with open(os.path.join(self.lists, report_id + ".toml"), "w",
                      encoding="utf-8") as f:
                f.write(lists)

    def run(self, *extra):
        with open(os.path.join(self.build, "rom-tests.txt"), "w",
                  encoding="utf-8") as f:
            for name, source, path, model, *_ in self.tests:
                f.write(f"{name}\t{source}\t{path}\t{model}\n")
        inventory = os.path.join(self.folder, "inventory.json")
        with open(inventory, "w", encoding="utf-8") as f:
            json.dump({"tests": [
                {"name": t[0], "properties": [
                    {"name": "LABELS", "value": t[4]},
                    {"name": "DISABLED", "value": t[5]}]}
                for t in self.tests]}, f)
        junit = os.path.join(self.folder, "junit.xml")
        with open(junit, "w", encoding="utf-8") as f:
            f.write("<testsuite>\n")
            for name, *_, status in self.tests:
                if status == "skipped":
                    f.write(f'<testcase name="{name}" status="notrun">'
                            '<skipped message="SKIP_RETURN_CODE=77"/>'
                            "</testcase>\n")
                elif status == "notrun":
                    f.write(f'<testcase name="{name}" status="notrun">'
                            '<skipped message="Not Run"/></testcase>\n')
                elif status:
                    f.write(f'<testcase name="{name}" status="{status}"/>'
                            "\n")
            f.write("</testsuite>\n")
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), \
                contextlib.redirect_stderr(err):
            code = rom_report.main([
                "--build", self.build, "--lists", self.lists, "--out",
                self.out, "--inventory", inventory, "--junit", junit,
                *extra])
        return code, out.getvalue(), err.getvalue()

    def read(self, *path):
        with open(os.path.join(self.out, *path), encoding="utf-8") as f:
            return f.read()


class RomReportTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)

    def bench(self, **kwargs):
        return Bench(self.tmp.name, **kwargs)

    def test_report(self):
        bench = self.bench()
        code, out, err = bench.run()
        self.assertEqual(code, 0, err)
        self.assertEqual(bench.read("one", "test-report.md"), """\
# Test Report: one (5/11)

Command: `make rom-report REPORT=one`

| family | rom | status | info |
| --- | --- | --- | --- |
| alpha | pass.gb (DMG-B) | ✅ |  |
| alpha | pass.gb (MGB) | ✅ |  |
| alpha | known.gb | ❌ | known failure; a note |
| alpha | pending.gb | ❌ | pending |
| alpha | held.gb | ❌ | held-out, not run |
| alpha | cgb.gb | ❌ | needs the CGB |
| alpha | shown.gb | ✅ |  |
| alpha | extra.gbc | ℹ️ | a tool |
| beta | skip.gb | ❌ | skipped: an asset could not be fetched |
| beta | which.gb | ℹ️ | prints the model |
| beta | far.gb | ❌ | needs the SGB |
""")
        page = bench.read("one", "index.html")
        self.assertIn("<h1>gb-c ROM report: one</h1>", page)
        self.assertIn("<strong>5/11</strong>", page)
        self.assertIn('<td>pass.gb (MGB)</td><td class="status-pass">',
                      page)
        self.assertIn('<a href="one/index.html">one</a></td><td>5/11</td>'
                      '<td>45%</td>'
                      '<td class="status-fail">', bench.read("index.html"))
        self.assertIn("| one | 5 | 11 | 2 | 1 |", out)
        self.assertIn("- `alpha` `known.gb`: known failure; a note", out)
        self.assertIn("- 1 with no test yet: needs the CGB", out)
        self.assertIn("- `beta` `skip.gb`: skipped: an asset", out)
        self.assertIn("::warning::1 rows", err)
        # A disabled row is inventory: not run, not shown, not counted,
        # whatever its test does.
        self.assertNotIn("off.gb", bench.read("one", "test-report.md"))
        self.assertNotIn("off.gb", page)

    def test_a_test_that_fails_is_a_regression(self):
        for status in ("fail", "notrun", None):
            with self.subTest(status=status):
                tests = [t[:6] + (status,) if t[0] == "t-pass-hashes"
                         else t for t in TESTS]
                bench = Bench(tempfile.mkdtemp(dir=self.tmp.name),
                              tests=tests)
                code, out, _ = bench.run()
                self.assertEqual(code, 1)
                self.assertIn("| alpha | pass.gb (DMG-B) | ❌ | REGRESSION: "
                              "t-pass-hashes left its noted result |",
                              bench.read("one", "test-report.md"))
                self.assertIn("**one: 1 REGRESSION**", out)

    def test_a_known_failure_that_passes_is_a_regression(self):
        # CTest inverts a known failure (WILL_FAIL or a pinned verdict):
        # the test fails when the ROM stops failing as noted.
        tests = [t[:6] + ("fail",) if t[0] == "t-known" else t
                 for t in TESTS]
        code, _, _ = self.bench(tests=tests).run()
        self.assertEqual(code, 1)

    def test_a_skip_beside_a_result_keeps_both(self):
        tests = [t[:6] + ("skipped",) if t[0] == "t-known" else t
                 for t in TESTS] + [
            ("t-known-2", "src", "a/known.gb", "dmg-b", ["known-failure"],
             False, "run"),
            ("t-pass-3", "src", "a/pass.gb", "dmg-b", [], False,
             "skipped")]
        bench = self.bench(tests=tests)
        code, _, err = bench.run()
        self.assertEqual(code, 0, err)
        report = bench.read("one", "test-report.md")
        self.assertIn("| alpha | known.gb | ❌ | skipped: an asset could "
                      "not be fetched; known failure; a note |", report)
        self.assertIn("| alpha | pass.gb (DMG-B) | ❌ | skipped: an asset "
                      "could not be fetched |", report)
        self.assertIn("# Test Report: one (4/11)", report)
        self.assertIn("::warning::3 rows", err)

    def test_a_row_names_one_test_of_its_rom(self):
        # A ROM with a subtest a row (rtc3test): each row shows its own
        # test, so one that fails does not turn the other rows red.
        lists = """
[[family]]
name = "first"
source = "src"
root = "a/"
rows = [{ rom = "pass.gb", test = "t-pass" }]

[[family]]
name = "second"
source = "src"
root = "a/"
rows = [{ rom = "pass.gb", test = "t-pass-hashes" }]
"""
        tests = [t[:6] + ("fail",) if t[0] == "t-pass-hashes" else t
                 for t in TESTS]
        bench = self.bench(lists=lists, tests=tests)
        code, _, err = bench.run()
        self.assertEqual(code, 1, err)
        report = bench.read("one", "test-report.md")
        self.assertIn("| first | pass.gb | ✅ |  |", report)
        self.assertIn("| second | pass.gb | ❌ | REGRESSION: t-pass-hashes",
                      report)
        # A test that does not run the row's ROM on its model is a typo.
        code, _, err = Bench(
            tempfile.mkdtemp(dir=self.tmp.name),
            lists=lists.replace('"t-pass-hashes"', '"t-known"')).run()
        self.assertEqual(code, 2)
        self.assertIn('test = "t-known" does not run it on DMG-B', err)
        # A row with no test stands for every test of its ROM: beside a
        # row that names one it is the same ROM twice.
        for extra in ('"pass.gb"', '{ rom = "pass.gb", test = "t-pass" }'):
            code, _, err = Bench(
                tempfile.mkdtemp(dir=self.tmp.name),
                lists=lists.replace('test = "t-pass" }]',
                                    'test = "t-pass" }, ' + extra + "]")
            ).run()
            self.assertEqual(code, 2, extra)
            self.assertIn("listed twice", err)
        # test names a test that runs the row: not for a row with none.
        for key in ('missing = "later"', 'kind = "info"'):
            code, _, err = Bench(
                tempfile.mkdtemp(dir=self.tmp.name),
                lists=lists.replace('test = "t-pass" }]',
                                    'test = "t-pass", ' + key + " }]")
            ).run()
            self.assertEqual(code, 2, key)
            self.assertIn("with neither missing nor kind", err)

    def test_the_index_shows_the_share_and_a_whole_report_in_bold(self):
        lists = """
[[family]]
name = "alpha"
source = "src"
root = "a/"
rows = ["pass.gb", { rom = "extra.gbc", kind = "info" }]
"""
        bench = self.bench(lists=lists)
        code, _, err = bench.run()
        self.assertEqual(code, 0, err)
        self.assertIn('<td>2/2</td><td><strong>100%</strong></td>'
                      '<td class="status-pass">', bench.read("index.html"))
        # Rounded down: 100% is only ever a report with no row failing.
        self.assertEqual(rom_report.percent(199, 200), "99%")
        self.assertEqual(rom_report.percent(0, 0), "-")

    def test_one_report(self):
        bench = self.bench(ids=("one", "two"))
        code, out, err = bench.run("--report", "two")
        self.assertEqual(code, 0, err)
        self.assertTrue(os.path.isfile(
            os.path.join(bench.out, "two", "test-report.md")))
        self.assertFalse(os.path.exists(os.path.join(bench.out, "one")))
        # The index lists every report: one report does not rewrite it.
        self.assertFalse(os.path.exists(
            os.path.join(bench.out, "index.html")))
        self.assertNotIn("| one |", out)
        code, _, err = bench.run("--report", "three")
        self.assertEqual(code, 2)
        self.assertIn("there is no report three", err)

    def wrong(self, old, new, message, tests=None):
        self.assertIn(old, LIST)
        bench = Bench(tempfile.mkdtemp(dir=self.tmp.name),
                      lists=LIST.replace(old, new), tests=tests)
        code, _, err = bench.run()
        self.assertEqual(code, 2, err)
        self.assertIn(message, err)
        self.assertFalse(os.path.exists(bench.out))

    def test_wrong_lists(self):
        self.wrong('model = "MGB"', 'model = "GBC"', "'GBC' is not a model")
        self.wrong('model = "MGB" }', 'model = "MGB", colour = "x" }',
                   "a row needs rom and takes")
        self.wrong('whole = true', 'whole = true\nphase = "4"',
                   "unknown key in a family: phase")
        self.wrong('"pending.gb",', '"pending.gb", "pending.gb",',
                   "pending.gb on DMG-B is listed twice")
        self.wrong('"held.gb",', '"cgb.gb",',
                   "cgb.gb: no test runs it on DMG-B; say why with missing")
        self.wrong('{ rom = "known.gb", info = "a note" }',
                   '{ rom = "known.gb", missing = "soon" }',
                   "t-known runs it on DMG-B: the row drops missing")
        self.wrong('{ rom = "known.gb", info = "a note" }',
                   '{ rom = "known.gb", kind = "info" }',
                   "is listed as not a test and t-known runs it")
        self.wrong('rom = "cgb.gb"', 'rom = "cbg.gb"',
                   "a/cbg.gb is not in the source src")
        self.wrong('kind = "info", info = "prints the model"',
                   'kind = "info", missing = "x"',
                   "takes info, not missing")
        # A whole family names every ROM under its root; other files
        # and other folders of the source are not its business.
        self.wrong('  { rom = "extra.gbc", kind = "info", info = "a tool" '
                   '},\n', '', "one: no row names a/extra.gbc")
        self.wrong('{ rom = "shown.gb", path = "sub/real name.gb" }',
                   '{ rom = "shown.gb", path = "pass.gb" }',
                   "shown.gb on DMG-B is listed twice")
        self.wrong('"pending.gb",', '"pending.gb", "off.gb",',
                   "off.gb on DMG-B is listed twice")
        self.wrong('rom = "off.gb"', 'rom = "of.gb"',
                   "a/of.gb is not in the source src")
        self.wrong('disabled = true', 'disabled = "yes"',
                   "disabled is true or false")
        self.wrong('name = "beta"\nsource = "other"',
                   'name = "beta"\nwhole = true', "whole needs a source")

    def test_a_row_of_a_source_not_fetched(self):
        # beta's source has no folder: its rows are not checked against
        # it, and a row with missing may name a ROM gb-c does not fetch.
        code, _, err = self.bench().run()
        self.assertEqual(code, 0, err)

    def test_the_index_names_its_revision(self):
        bench = self.bench()
        bench.run()
        self.assertNotIn(" from <code>", bench.read("index.html"))
        bench.run("--revision", "0123456789abcdef0123")
        self.assertIn(" from <code>0123456789ab</code>. Counts",
                      bench.read("index.html"))
        self.assertIn(" From <code>0123456789ab</code>. ",
                      bench.read("one", "index.html"))

    def test_the_index_says_rows_were_skipped(self):
        bench = self.bench()
        bench.run()
        self.assertIn("<p class=\"meta\">1 rows were skipped",
                      bench.read("index.html"))

    def test_a_fault_of_the_script_is_not_a_regression(self):
        # 1 publishes the pages (rom-reports-pages.yml), so a fault must
        # not give it, nor leave a page half written.
        def fault(*_):
            raise KeyError("fault")
        saved = rom_report.render_index
        rom_report.render_index = fault
        self.addCleanup(setattr, rom_report, "render_index", saved)
        bench = self.bench()
        code, _, err = bench.run()
        self.assertEqual(code, 2)
        self.assertIn("KeyError", err)
        self.assertFalse(os.path.exists(os.path.join(bench.out,
                                                     "index.html")))
        self.assertFalse(os.path.exists(os.path.join(bench.out, "one")))

    def test_no_build(self):
        bench = self.bench()
        os.makedirs(bench.build, exist_ok=True)
        with contextlib.redirect_stderr(io.StringIO()) as err:
            code = rom_report.main(["--build", bench.folder])
        self.assertEqual(code, 2)
        self.assertIn("configure the build first", err.getvalue())


class ParseListsTest(unittest.TestCase):
    """The reader used where Python has no tomllib (older than 3.11)."""

    def test_reads_what_tomllib_reads(self):
        here = os.path.dirname(os.path.abspath(__file__))
        lists = os.path.join(here, "..", "..", "tests", "roms", "reports")
        texts = [LIST, 'a = "q \\" \\\\ # x" # y\nb = [ ]\nc = [\n"d",\n]\n']
        for name in sorted(os.listdir(lists)):
            with open(os.path.join(lists, name), encoding="utf-8") as f:
                texts.append(f.read())
        self.assertGreater(len(texts), 6)
        for text in texts:
            parsed = rom_report.parse_lists(text)
            self.assertTrue(parsed)
            if rom_report.tomllib:
                self.assertEqual(parsed, rom_report.tomllib.loads(text))

    def test_refuses_the_rest_of_toml(self):
        for text in ('a = 1', "a = 'x'", '[t]\na = "b"', 'a = "\\n"',
                     'a = [ "x" "y" ]', 'a = { b = "c", }', 'a = "x',
                     'a = "x"\na = "y"', 'a.b = "x"', 'a = ', 'a = ['):
            with self.subTest(text=text):
                with self.assertRaises(rom_report.ListSyntaxError):
                    rom_report.parse_lists(text)

    def test_a_report_without_tomllib(self):
        saved = rom_report.tomllib
        rom_report.tomllib = None
        self.addCleanup(setattr, rom_report, "tomllib", saved)
        with tempfile.TemporaryDirectory() as folder:
            bench = Bench(folder)
            code, _, err = bench.run()
            self.assertEqual(code, 0, err)
            self.assertIn("# Test Report: one (5/11)",
                          bench.read("one", "test-report.md"))
        with tempfile.TemporaryDirectory() as folder:
            code, _, err = Bench(folder, lists=LIST + "x = 1\n").run()
            self.assertEqual(code, 2)
            self.assertIn("one.toml: line", err)


class RepositoryListsTest(unittest.TestCase):
    """The lists the repository holds parse, each row once."""

    def test_lists(self):
        here = os.path.dirname(os.path.abspath(__file__))
        lists = os.path.join(here, "..", "..", "tests", "roms", "reports")
        reports = rom_report.load_lists(lists)
        self.assertEqual(reports[0][0], "gb-emulator-shootout")
        for _, families in reports:
            self.assertTrue(families)


if __name__ == "__main__":
    unittest.main()
