#!/usr/bin/env python3
"""Benchmark and profile checks on a synthetic C day and a real Go day, with synthetic inputs."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


FIXTURE = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else None
BINARY = Path(sys.argv.pop(1)).resolve() if len(sys.argv) > 1 else None
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import measure  # noqa: E402


CALLGRIND = """# callgrind format
positions: line
events: Ir D1mr D1mw Bcm
summary: 160 3 0 1

ob=/bin/aoc
fl=/days/a_day.c
fn=solve
10 20 1
11 30 0 0 1
cfi=/lib/n_data.c
cfn=lookup
calls=1 5
11 100 2
fi=/days/helpers.h
4 5
fe=/days/a_day.c
12 5

fl=/lib/n_data.c
fn=lookup
5 100 2
"""

SUMMARY = """Memory summary
----------------------------------------------
 - Current: 1 allocation(s), 8 B live

Hotspots (>= 1 allocations from a single call site):
----------------------------------------------
{sites}----------------------------------------------
"""

SITE = """{site}
 - Allocations: {made}
 - Freed: {freed}
 - Total: {size}
 - Note: check whether this runs inside a loop

"""


class ReportTests(unittest.TestCase):
    def write(self, text):
        handle = tempfile.NamedTemporaryFile("w", delete=False)
        self.addCleanup(os.unlink, handle.name)
        with handle:
            handle.write(text)
        return Path(handle.name)

    def test_callgrind_separates_self_called_and_inlined_costs(self):
        events, functions, lines = measure.read_callgrind(self.write(CALLGRIND))
        self.assertEqual(events, ["Ir", "D1mr", "D1mw", "Bcm"])
        self.assertEqual(lines[("/days/a_day.c", 11)], [[30, 0, 0, 1], [100, 2, 0, 0]])
        self.assertEqual(lines[("/days/helpers.h", 4)][0][0], 5)
        self.assertEqual(lines[("/days/a_day.c", 12)][0][0], 5)
        self.assertEqual(functions[("/days/a_day.c", "solve")][0], 60)
        self.assertEqual(functions[("/lib/n_data.c", "lookup")][0], 100)

    def test_callgrind_report_ranks_the_line_that_costs_most_with_its_callees(self):
        total, report = measure.callgrind_report(self.write(CALLGRIND), "solve")
        self.assertEqual(total, 160)
        hot = [line for line in report if "a_day.c:" in line]
        self.assertIn("a_day.c:11", hot[0])
        self.assertIn("62.5%", hot[0])
        self.assertFalse(any("n_data.c:5" in line for line in report))

    def test_callgrind_report_says_when_line_information_is_missing(self):
        stripped = CALLGRIND.replace("/days/a_day.c", "???")
        _, report = measure.callgrind_report(self.write(stripped), "solve")
        self.assertIn("needs debug symbols", "\n".join(report))

    def test_callgrind_report_requires_the_solver(self):
        with self.assertRaisesRegex(ValueError, "solver symbol"):
            measure.callgrind_report(self.write(CALLGRIND), "absent")

    def test_allocations_are_the_difference_between_snapshots(self):
        runner = SITE.format(site="/aoc/a_repl.c:5", made=1, freed=0, size="64 B")
        solver = SITE.format(site="/aoc/a_day.c:9", made=8, freed=6, size="512 B")
        text = SUMMARY.format(sites=runner) + SUMMARY.format(sites=runner + solver)
        report = "\n".join(measure.allocation_report(text, 4))
        self.assertIn("a_day.c:9", report)
        self.assertNotIn("a_repl.c", report)
        row = next(line for line in report.splitlines() if "a_day.c:9" in line).split()
        self.assertEqual(row[:4], ["2.0", "2", "512", "B"])

    def test_allocation_report_states_what_it_cannot_show(self):
        self.assertIn("no Nexus allocations", "\n".join(measure.allocation_report(SUMMARY.format(sites="") * 2, 1)))
        self.assertIn("unavailable", "\n".join(measure.allocation_report(SUMMARY.format(sites=""), 1)))
        cut = (SUMMARY.format(sites="") * 2)[:-20]
        self.assertIn("truncated", "\n".join(measure.allocation_report(cut, 1)))

    def test_pprof_rows_include_inlined_frames(self):
        row = "     1.62s 75.70% 75.70%      1.70s 79.44%  day1.main /aoc/day1/main.go:39 (inline)"
        self.assertEqual(measure.PPROF_LINE.match(row).groups(), ("1.62s", "75.70", "1.70s", "79.44", "/aoc/day1/main.go", "39"))


@unittest.skipUnless(FIXTURE and BINARY, "pass the fixture runner and aoc binary paths to test measurements")
class MeasurementTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="aoc measure ")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.input = self.root / "input with spaces.txt"
        self.input.write_text(" synthetic \n")
        self.measurements = self.root / "measurements"

    def invoke(self, *arguments, binary=None, text=None):
        environment = {**os.environ, "AOC_MEASUREMENTS_DIR": str(self.measurements)}
        result = subprocess.run([str(binary or FIXTURE), *arguments], input=text, capture_output=True, text=True,
                                cwd=self.root, env=environment, timeout=150)
        self.assertGreaterEqual(result.returncode, 0, result.stderr)
        return result

    def only_run(self):
        directories = list(self.measurements.iterdir())
        self.assertEqual(len(directories), 1)
        return directories[0], json.loads((directories[0] / "metadata.json").read_text())

    def test_c_bench_keeps_every_sample(self):
        result = self.invoke("bench", "2099", "25", "--input=input with spaces.txt", "--samples=3")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("3 samples; median", result.stdout)
        self.assertNotIn("fixture", result.stdout)
        directory, metadata = self.only_run()
        self.assertEqual(metadata["status"], "complete")
        self.assertEqual(len(metadata["result"]["samples"]), 3)
        self.assertGreater(metadata["result"]["iterations"], 0)
        self.assertIn("median", (directory / "summary.txt").read_text())

    def test_c_bench_honours_explicit_iterations(self):
        result = self.invoke("bench", "2099", "25", f"--input={self.input}", "--samples=2", "--iterations=3")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.only_run()[1]["result"]["iterations"], 3)

    def test_failing_solver_is_reported_and_recorded(self):
        self.input.write_text("!")
        result = self.invoke("bench", "2099", "25", f"--input={self.input}")
        self.assertEqual(result.returncode, 1)
        self.assertIn("fixture failure requested", result.stderr)
        self.assertEqual(self.only_run()[1]["status"], "failed")

    def test_invalid_controls_are_rejected(self):
        for option in ["--samples=0", "--iterations=1000001", "--seconds=2", "--unknown=1", "--report=/nonexistent/report"]:
            with self.subTest(option=option):
                result = self.invoke("bench", "2099", "25", f"--input={self.input}", option)
                self.assertEqual(result.returncode, 1, result.stdout)
        result = self.invoke("bench", "2099", "24", "--lang=c", f"--input={self.input}")
        self.assertEqual(result.returncode, 1)
        self.assertIn("No compiled C solution", result.stderr)

    @unittest.skipUnless(shutil.which("valgrind") and shutil.which("callgrind_annotate"), "Valgrind unavailable")
    def test_c_profile_names_hot_lines_and_allocations(self):
        result = self.invoke("profile", "2099", "25", f"--input={self.input}", "--iterations=2")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("Hottest lines of your solution", result.stdout)
        self.assertRegex(result.stdout, r"a_y2099_day25\.c:\d+\s+\*value = \(\*value \* 1664525u\)")
        self.assertIn("aoc_y2099_day25_solve (a_y2099_day25.c)", result.stdout)
        if "need a Debug build" not in result.stdout:
            # One 8-byte allocation per solve, over two solves.
            self.assertRegex(result.stdout, r"(?m)^\s+1\.0\s+0\s+16 B\s+a_y2099_day25\.c:\d+\s+storage = ")
        directory, metadata = self.only_run()
        self.assertGreater(metadata["result"]["instruction_count"], 20000)
        for name in ["callgrind.out", "functions-self.txt", "functions-inclusive.txt", "summary.txt"]:
            self.assertTrue((directory / name).is_file(), name)

    def test_repl_measures_and_survives_a_failed_command(self):
        command = f'bench 2099 25 --input "{self.input}" --samples 2'
        result = self.invoke(text=f'{command}\nbench 2099 25 --input="{self.input}" --samples=0\nlist\nquit\n')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("2 samples; median", result.stdout)
        self.assertIn("samples must be 1..1000", result.stderr)
        self.assertIn("2099 25 c", result.stdout)

    @unittest.skipUnless(shutil.which("go"), "Go toolchain unavailable")
    def test_go_bench_reports_allocations(self):
        self.input.write_text("L50\nR1\n")
        result = self.invoke("bench", "2025", "1", "--lang=go", f"--input={self.input}", "--samples=2", binary=BINARY)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("2 samples; median", result.stdout)
        self.assertIn("allocs/op", result.stdout)

    @unittest.skipUnless(shutil.which("go"), "Go toolchain unavailable")
    def test_go_profile_names_hot_lines(self):
        self.input.write_text("L50\nR1\n")
        result = self.invoke("profile", "2025", "1", "--lang=go", f"--input={self.input}", "--seconds=1", binary=BINARY)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertRegex(result.stdout, r"main\.go:\d+\s+input := aocshared\.GetInput")
        self.assertIn("Allocating lines of your solution", result.stdout)
        self.assertNotIn("zz_aoc_measure_generated_test.go", result.stdout)
        directory, _ = self.only_run()
        for name in ["cpu.pprof", "heap.pprof", "cpu-lines.txt", "summary.txt"]:
            self.assertTrue((directory / name).is_file(), name)


if __name__ == "__main__":
    unittest.main()
