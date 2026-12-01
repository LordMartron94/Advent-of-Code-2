#!/usr/bin/env python3
"""Native timing and isolated diagnostic profiles for AoC implementations."""

import argparse
from datetime import datetime, timezone
import functools
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile

import aoc


ROWS = 10

GO_BENCHMARK = '''package main

import (
    "os"
    "testing"
)

func BenchmarkAocSolution(b *testing.B) {
    sink, err := os.OpenFile(os.DevNull, os.O_WRONLY, 0)
    if err != nil { b.Fatal(err) }
    stdout, stderr := os.Stdout, os.Stderr
    os.Stdout, os.Stderr = sink, sink
    defer func() {
        os.Stdout, os.Stderr = stdout, stderr
        if err := sink.Close(); err != nil { b.Fatal(err) }
    }()
    b.ResetTimer()
    for i := 0; i < b.N; i++ { main() }
    b.StopTimer()
}
'''

# A `pprof -top -lines` row: flat flat% sum% cum cum% function /path/file.go:line [(inline)]
PPROF_LINE = re.compile(r"^\s*(\S+)\s+([0-9.]+)%\s+[0-9.]+%\s+(\S+)\s+([0-9.]+)%\s+.+? (/.+?):(\d+)(?: \(inline\))?$")

# A call site in a Nexus memory summary.
NEXUS_SITE = re.compile(r"(?m)^(.+):(\d+)\n - Allocations: (\d+)\n - Freed: (\d+)\n - Total: (.+)$")


def bounded_integer(value, minimum, maximum, name):
    if not re.fullmatch(r"[0-9]+", value) or not minimum <= int(value) <= maximum:
        raise ValueError(f"{name} must be {minimum}..{maximum}")
    return int(value)


@functools.lru_cache(maxsize=None)
def source_lines(path):
    try:
        return Path(path).read_text(errors="replace").splitlines()
    except OSError:
        return []


def located(path, number):
    """'file:line' plus the source text, so a hot spot is readable without opening the file."""
    lines = source_lines(path)
    text = lines[number - 1].strip() if 0 < number <= len(lines) else ""
    if len(text) > 72:
        text = text[:69] + "..."
    return f"{Path(path).name + ':' + str(number):<24} {text}"


def read_callgrind(path):
    """Event names, self cost per function, and [self, called] cost per source line.

    Expects --compress-strings=no --compress-pos=no.
    """
    events, functions, lines = [], {}, {}
    source = home = function = ""
    called = False
    with path.open(errors="replace") as stream:
        for text in stream:
            text = text.rstrip("\n")
            if text[:1].isdigit():
                number, *counts = [int(field) for field in text.split()]
                costs = lines.setdefault((source, number), [[0] * len(events), [0] * len(events)])
                # The line after calls= is the callee's inclusive cost, charged to the calling line.
                if called:
                    targets = [costs[1]]
                else:
                    targets = [costs[0], functions.setdefault((home, function), [0] * len(events))]
                called = False
                for target in targets:
                    for position, count in enumerate(counts):
                        target[position] += count
            elif text.startswith("fl="):
                source = home = text[3:]
            elif text.startswith(("fi=", "fe=")):
                source = text[3:]
            elif text.startswith("fn="):
                function = text[3:]
                source = home
            elif text.startswith("calls="):
                called = True
            elif text.startswith("events:"):
                events = text.split()[1:]
    return events, functions, lines


def callgrind_report(path, symbol):
    events, functions, lines = read_callgrind(path)
    column = {name: position for position, name in enumerate(events)}

    def count(cost, *names):
        return sum(cost[column[name]] for name in names if name in column)

    total = sum(count(own, "Ir") for own, _ in lines.values())
    solver = next((home for home, name in functions if name == symbol), None)
    if not total or solver is None:
        raise ValueError("Callgrind collected no instructions; check that the solver symbol is available")

    hot = []
    for (source, number), (own, called) in lines.items():
        # Callgrind writes ??? when a binary has no line information.
        if solver == "???" or os.path.dirname(source) != os.path.dirname(solver):
            continue
        both = [first + second for first, second in zip(own, called)]
        # Recursion can charge one instruction to a calling line more than once.
        share = min(count(both, "Ir"), total)
        if share * 1000 >= total:
            hot.append((share, count(own, "Ir"), min(count(called, "Ir"), total), count(both, "D1mr", "D1mw"),
                        count(both, "ILmr", "DLmr", "DLmw"), count(both, "Bcm", "Bim"), source, number))
    hot.sort(reverse=True)

    report = [f"Instructions executed by the solver and its callees: {total:,}", "",
              "Hottest lines of your solution ('calls' is work in functions called from the line; misses include it)",
              f"{'self':>7} {'calls':>7} {'D1 miss':>10} {'LL miss':>9} {'br miss':>9}  location                 source"]
    for _, own, called, first_level, last_level, branches, source, number in hot[:ROWS]:
        report.append(f"{own / total:>7.1%} {called / total:>7.1%} {first_level:>10,} {last_level:>9,} {branches:>9,}  "
                      f"{located(source, number)}")
    if not hot:
        report.append("  No line information for the solver; the binary needs debug symbols (-g).")

    report += ["", "Hottest functions anywhere (self)",
               f"{'self':>7} {'instructions':>14} {'D1 miss':>10} {'br miss':>9}  function (file)"]
    ranked = sorted(functions.items(), key=lambda item: count(item[1], "Ir"), reverse=True)
    for (home, name), cost in ranked[:ROWS]:
        report.append(f"{count(cost, 'Ir') / total:>7.1%} {count(cost, 'Ir'):>14,} {count(cost, 'D1mr', 'D1mw'):>10,} "
                      f"{count(cost, 'Bcm', 'Bim'):>9,}  {name} ({Path(home).name})")
    return total, report


def allocation_report(text, iterations):
    """What changed between the two Nexus memory summaries that bracket the solver."""
    snapshots = [{(path, int(number)): (int(made), int(freed), size) for path, number, made, freed, size in NEXUS_SITE.findall(block)}
                 for block in text.split("Memory summary\n")[1:]]
    complete = len(snapshots) == 2 and text.rstrip().endswith("-" * 46)
    if len(snapshots) != 2:
        return ["Allocation call sites unavailable: the Nexus summary did not fit the report buffer."]
    before, after = snapshots
    sites = []
    for site, (made, freed, size) in after.items():
        earlier_made, earlier_freed, _ = before.get(site, (0, 0, ""))
        if made > earlier_made:
            # Nexus rounds byte totals, so they are exact only for sites first reached by the solver.
            sites.append((made - earlier_made, (made - earlier_made) - (freed - earlier_freed),
                          "-" if site in before else size, site))
    sites.sort(reverse=True)

    report = ["Allocations by call site (Nexus tracking)"]
    if sites:
        report.append(f"{'per solve':>10} {'unfreed':>8} {'all solves':>11}  location                 source")
    else:
        report.append("  The solver made no Nexus allocations.")
    for made, unfreed, size, site in sites[:ROWS]:
        report.append(f"{made / iterations:>10,.1f} {unfreed:>8,} {size:>11}  {located(*site)}")
    if not complete:
        report.append("  The list is truncated; see allocations.txt.")
    return report


def pprof_command(environment):
    installed = shutil.which("pprof")
    if installed:
        return [installed]
    probe = subprocess.run(["go", "tool", "pprof", "-h"], env=environment, capture_output=True, text=True, check=False)
    if "no such tool" not in probe.stderr and "usage" in (probe.stdout + probe.stderr).lower():
        return ["go", "tool", "pprof"]
    local = aoc.ROOT / ".cache/tools/pprof"
    if not local.is_file():
        local.parent.mkdir(parents=True, exist_ok=True)
        print("Building local pprof from the installed Go sources...", flush=True)
        build_environment = environment.copy()
        build_environment["GOWORK"] = "off"
        result = subprocess.run(["go", "build", "-p=2", "-o", str(local), "cmd/pprof"],
                                env=build_environment, capture_output=True, text=True, check=False)
        if result.returncode:
            raise ValueError("pprof is unavailable; install the Go pprof tool. " + result.stderr[-2000:])
    return [str(local)]


def pprof_report(directory, package, analyzer, environment):
    """Run the pprof views over the saved profiles and condense them to the lines worth looking at."""
    own = "^" + re.escape(package) + r"\."
    lines = ["-top", "-lines", f"-nodecount={ROWS}", "-show=" + own, "-hide=BenchmarkAocSolution"]
    views = {
        "cpu-hot-lines.txt": ("cpu.pprof", lines),
        "cpu-top.txt": ("cpu.pprof", ["-top", f"-nodecount={ROWS}"]),
        "cpu-lines.txt": ("cpu.pprof", ["-list=" + own, "-hide=BenchmarkAocSolution"]),
        "alloc-hot-lines.txt": ("heap.pprof", ["-sample_index=alloc_space"] + lines),
    }
    output = {}
    for name, (profile, options) in views.items():
        result = subprocess.run(analyzer + options + [str(directory / "solution.test"), str(directory / profile)],
                                env=environment, capture_output=True, text=True, check=False)
        (directory / name).write_text(result.stdout + result.stderr)
        if result.returncode:
            raise ValueError(f"pprof analysis failed; raw profiles retained; see {name}")
        output[name] = result.stdout.splitlines()

    report = []
    for title, name in [("Hottest lines of your solution (CPU; 'total' adds your own functions called from the line)", "cpu-hot-lines.txt"),
                        ("Allocating lines of your solution (sampled bytes over the whole run)", "alloc-hot-lines.txt")]:
        rows = [match.groups() for match in map(PPROF_LINE.match, output[name]) if match]
        report += ["", title]
        if rows:
            report.append(f"{'self':>10} {'':>7} {'total':>7}  location                 source")
        else:
            report.append("  No samples landed in your package; raise --seconds.")
        for flat, flat_percent, _, total_percent, path, number in rows:
            report.append(f"{flat:>10} {flat_percent + '%':>7} {total_percent + '%':>7}  {located(path, int(number))}")

    table = next((index for index, line in enumerate(output["cpu-top.txt"]) if "flat%" in line), 0)
    report += ["", "Hottest functions anywhere (CPU, self)"] + output["cpu-top.txt"][table:]
    return report


def measure_go(args, directory, source_input):
    day_directory = aoc.legacy_path(args.year, args.day)
    if not (day_directory / "main.go").is_file():
        raise ValueError(f"no Go implementation for {args.year} day {args.day}")
    environment = aoc.go_workspace(day_directory, directory, source_input)
    driver = directory / "driver_test.go"
    driver.write_text(GO_BENCHMARK)
    overlay = directory / "overlay.json"
    virtual = day_directory / "zz_aoc_measure_generated_test.go"
    if virtual.exists():
        raise ValueError(f"reserved benchmark filename already exists: {virtual}")
    overlay.write_text(json.dumps({"Replace": {str(virtual): str(driver)}}))
    binary = directory / "solution.test"
    command = ["go", "test", "-c", "-p=2", "-mod=readonly", "-overlay", str(overlay), "-o", str(binary), "."]
    # Only the compiler is throttled; the measured program keeps the caller's GOMAXPROCS.
    build = subprocess.run(command, cwd=day_directory, env={"GOMAXPROCS": "2", **environment},
                           capture_output=True, text=True, check=False)
    (directory / "build.log").write_text(build.stdout + build.stderr)
    if build.returncode:
        raise ValueError("Go benchmark build failed; see build.log: " + build.stderr[-2000:])
    profile = args.action == "profile"
    duration = f"{args.iterations}x" if args.iterations else (f"{args.seconds}s" if profile else "100ms")
    command = [str(binary), "-test.run=^$", "-test.bench=^BenchmarkAocSolution$", "-test.benchmem",
               "-test.benchtime=" + duration, "-test.count=" + ("1" if profile else str(args.samples))]
    analyzer = None
    if profile:
        analyzer = pprof_command(environment)
        command += ["-test.cpuprofile=" + str(directory / "cpu.pprof"), "-test.memprofile=" + str(directory / "heap.pprof")]
    run = subprocess.run(command, cwd=day_directory, env=environment, stdin=subprocess.DEVNULL,
                         capture_output=True, text=True, check=False)
    (directory / "go-output.txt").write_text(run.stdout + run.stderr)
    if run.returncode:
        raise ValueError("Go implementation failed; see go-output.txt: " + run.stderr[-2000:])
    matches = re.findall(r"(?m)^BenchmarkAocSolution(?:-\d+)?\s+(\d+)\s+([0-9.]+)\s+ns/op\s+(\d+)\s+B/op\s+(\d+)\s+allocs/op", run.stdout)
    if not matches:
        raise ValueError("Go did not return benchmark measurements; see go-output.txt")
    result = {"kind": "go-pprof" if profile else "go-benchmark", "scope": "whole Go main, including input reads and answer formatting",
              "samples": [{"iterations": int(n), "ns_per_op": float(ns), "bytes_per_op": int(size), "allocations_per_op": int(alloc)}
                          for n, ns, size, alloc in matches], "go_version": subprocess.check_output(["go", "version"], env=environment, text=True).strip()}
    if profile:
        package = subprocess.check_output(["go", "list", "-f", "{{.ImportPath}}", "."], cwd=day_directory,
                                          env=environment, text=True).strip()
        sample = result["samples"][0]
        result["profile_scope"] = "process-wide Go runtime profile during benchmark calibration and execution"
        result["report"] = "\n".join(
            ["Go CPU and allocation samples. Profiling overhead is included; use bench for timings.",
             f"Scope: {result['scope']}",
             f"Per run: {sample['allocations_per_op']:,} allocations, {sample['bytes_per_op']:,} bytes"]
            + pprof_report(directory, package, analyzer, environment)
            + ["", "Annotated source: cpu-lines.txt; raw profiles: cpu.pprof, heap.pprof"]) + "\n"
    return result


def measure_c(args, directory, source_input):
    profile = args.action == "profile"
    iterations = args.iterations or (1 if profile else 0)
    raw = directory / ("allocations.txt" if profile else "native.json")
    command = [str(args.binary), "__profile" if profile else "__bench", str(args.year), str(args.day),
               "--iterations=" + str(iterations), "--report=" + str(raw)]
    command += ["--example"] if args.example else ["--input=" + str(source_input)]
    symbol = f"aoc_y{args.year}_day{args.day:02}_solve"
    if profile:
        if not shutil.which("valgrind") or not shutil.which("callgrind_annotate"):
            raise ValueError("C profiling requires valgrind and callgrind_annotate")
        command = ["valgrind", "--tool=callgrind", "--collect-atstart=no", "--toggle-collect=" + symbol,
                   "--cache-sim=yes", "--branch-sim=yes", "--compress-strings=no", "--compress-pos=no",
                   "--callgrind-out-file=" + str(directory / "callgrind.out")] + command
    else:
        command.append("--samples=" + str(args.samples))
    with (directory / "execution.log").open("w") as log:
        run = subprocess.run(command, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=log, check=False)
    if run.returncode:
        raise ValueError("C implementation failed; see execution.log: " + (directory / "execution.log").read_text()[-2000:])
    if not profile:
        result = json.loads(raw.read_text())
        result["samples"] = [{"iterations": result["iterations"], "batch_ns": duration, "ns_per_op": duration / result["iterations"]}
                             for duration in result.pop("batch_ns")]
        return result
    total, hot = callgrind_report(directory / "callgrind.out", symbol)
    for name, inclusive in [("functions-self.txt", "no"), ("functions-inclusive.txt", "yes")]:
        annotation = subprocess.run(["callgrind_annotate", "--inclusive=" + inclusive, "--auto=yes", "--threshold=90",
                                     str(directory / "callgrind.out")], capture_output=True, text=True, check=False)
        (directory / name).write_text(annotation.stdout + annotation.stderr)
        if annotation.returncode:
            raise ValueError(f"Callgrind annotation failed; raw profile retained; see {name}")
    # The runner only writes allocation summaries when Nexus tracks memory (Debug builds).
    if raw.is_file():
        allocations = allocation_report(raw.read_text(errors="replace"), iterations)
        note = "Debug build: counts include unoptimized code and Nexus memory checks. Confirm with BUILD_TYPE=Release."
    else:
        allocations = ["Allocation call sites need a Debug build; Nexus memory tracking is off in this binary."]
        note = "Optimized build: inlined work is charged to the line it came from, so line attribution is approximate."
    report = "\n".join(
        [f"C profile over {iterations} solve(s): instruction counts and simulated cache/branch events, not timings.", note]
        + hot + [""] + allocations
        + ["", "Annotated source: functions-self.txt, functions-inclusive.txt; raw profile: callgrind.out"]) + "\n"
    return {"kind": "c-callgrind", "scope": "solver callback and callees only", "iterations": iterations,
            "instruction_count": total, "cache_events": "simulated", "branch_events": "simulated", "report": report}


def bench_summary(result):
    samples = [sample["ns_per_op"] for sample in result["samples"]]
    summary = (f"{len(samples)} samples; median {statistics.median(samples):,.1f} ns/op; "
               f"mean {statistics.mean(samples):,.1f}; min {min(samples):,.1f}; max {max(samples):,.1f}\n"
               f"Scope: {result['scope']}\n")
    if result["kind"] == "go-benchmark":
        return summary + (f"Median allocations: {statistics.median(s['allocations_per_op'] for s in result['samples']):g} allocs/op; "
                          f"{statistics.median(s['bytes_per_op'] for s in result['samples']):g} B/op\n")
    summary += (f"Solves per sample: {result['iterations']:,}\n"
                f"Build: {result['build_type']}; Nexus memory debugging: {result['memory_debug']}\n")
    if result["build_type"] == "Debug" or result["memory_debug"]:
        summary += "These timings include debug overhead. For representative numbers: make aoc BUILD_TYPE=Release\n"
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["bench", "profile"])
    parser.add_argument("binary", type=Path)
    parser.add_argument("year")
    parser.add_argument("day")
    parser.add_argument("--lang", choices=["c", "go"], required=True)
    input_options = parser.add_mutually_exclusive_group()
    input_options.add_argument("--input", type=Path)
    input_options.add_argument("--example", action="store_true")
    parser.add_argument("--iterations", default="0")
    parser.add_argument("--samples", default="9")
    parser.add_argument("--seconds", default="3")
    args = parser.parse_args()
    directory = None
    metadata = {"schema": 1, "status": "running", "action": args.action, "language": args.lang,
                "platform": platform.platform(), "created_utc": datetime.now(timezone.utc).isoformat()}
    try:
        args.year, args.day = aoc.date_value(args.year, args.day)
        args.iterations = bounded_integer(args.iterations, 0, 1000000, "iterations")
        args.samples = bounded_integer(args.samples, 1, 1000, "samples")
        args.seconds = bounded_integer(args.seconds, 1, 60, "seconds")
        if args.action == "bench" and args.seconds != 3:
            raise ValueError("--seconds is only supported by profile")
        if args.action == "profile" and args.samples != 9:
            raise ValueError("--samples is only supported by bench")
        if args.lang == "c" and args.seconds != 3:
            raise ValueError("C profiles use --iterations; --seconds controls Go CPU sampling")
        args.binary = args.binary.resolve(strict=True)
        if args.example:
            source_input = aoc.cache_path(args.year, args.day, example=True).resolve(strict=True)
        else:
            source_input = args.input.resolve(strict=True) if args.input else aoc.prepare_input(args.year, args.day)
        if not source_input.is_file() or source_input.stat().st_size > aoc.MAX_INPUT:
            raise ValueError("input must be a regular file no larger than 32 MiB")
        parent = Path(os.environ.get("AOC_MEASUREMENTS_DIR", aoc.ROOT / ".cache/measurements")).resolve()
        parent.mkdir(parents=True, exist_ok=True)
        prefix = f"{args.year}-day{args.day:02}-{args.lang}-{args.action}-"
        directory = Path(tempfile.mkdtemp(prefix=prefix, dir=parent))
        metadata.update(year=args.year, day=args.day, input=str(source_input), example=args.example,
                        input_sha256=hashlib.sha256(source_input.read_bytes()).hexdigest(),
                        binary=str(args.binary), binary_sha256=hashlib.sha256(args.binary.read_bytes()).hexdigest())
        revision = subprocess.run(["git", "-C", str(aoc.ROOT), "rev-parse", "HEAD"], capture_output=True, text=True, check=False)
        metadata["revision"] = revision.stdout.strip() if revision.returncode == 0 else "unavailable"
        status = subprocess.run(["git", "-C", str(aoc.ROOT), "status", "--porcelain"], capture_output=True, text=True, check=False)
        metadata["dirty"] = bool(status.stdout.strip()) if status.returncode == 0 else None
        (directory / "metadata.json").write_text(json.dumps(metadata, indent=2) + "\n")
        print(f"{args.action}: {args.year} day {args.day:02} ({args.lang}); solution output is discarded", flush=True)
        result = measure_c(args, directory, source_input) if args.lang == "c" else measure_go(args, directory, source_input)
        summary = bench_summary(result) if args.action == "bench" else result.pop("report")
        print(summary, end="")
        (directory / "summary.txt").write_text(summary)
        metadata.update(status="complete", result=result)
        return 0
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        metadata.update(status="failed", error=str(error))
        print(f"aoc: {error}", file=sys.stderr)
        return 1
    finally:
        if directory is not None:
            temporary = directory / "metadata.tmp"
            temporary.write_text(json.dumps(metadata, indent=2) + "\n")
            temporary.replace(directory / "metadata.json")
            print(f"Artifacts: {directory}", flush=True)


if __name__ == "__main__":
    sys.exit(main())
