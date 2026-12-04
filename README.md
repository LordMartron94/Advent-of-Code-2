# Advent of Code

One C executable, `aoc`, provides an Agora REPL for every year. C solutions
are linked into that executable; existing Go solutions remain standalone
programs launched by it. Puzzle algorithms belong in the day files.

From the MergeSource root:

```sh
make aoc JOBS=2
```

Use `make build_aoc JOBS=2` to build without launching. Pass a direct
command with `ARGS`, for example `make aoc JOBS=2 ARGS="list"`.

Inside the REPL:

```text
help
list
new 2024 2
fetch 2024 2
run 2024 1
run 2024 1 --example
run 2025 1 --lang=go
run 2024 1 --lang=c --input="/path/to/my sample.txt"
bench 2025 1 --lang=go
profile 2024 1
quit
```

Tab completes commands. Agora supplies quoting, command help, recoverable
errors, and terminal editing. A failed command leaves the REPL open.
`exit`, `quit`, and EOF leave the REPL. Input and helper paths are anchored
to this checkout, so the binary can be launched from another directory.
An explicit input path is resolved from the directory where you launched it.

The same commands can be used directly:

```sh
./build/Debug/bin/aoc list
./build/Debug/bin/aoc fetch 2024 1
./build/Debug/bin/aoc run 2025 1 --lang=go --input=/tmp/example.txt
```

Direct invocations accept options such as `--lang=...` with the equals sign.
They return a nonzero exit code on failure. The REPL also accepts Agora's
space-separated option values. C takes precedence when both languages exist;
use `--lang=go` to select Go explicitly. `list` includes unfinished C stubs.
The checked-in 2026 day 1 and 2024 day 1 C files report an explicit
"not implemented yet" error until you write the solutions.

## Input setup

Log into [Advent of Code](https://adventofcode.com/) in your browser. From
the browser's developer tools, copy the **value** of the `session` cookie
for `adventofcode.com`. Add it to MergeSource's existing private
`config/keys.env`:

```text
AOC_SESSION=<session-cookie-value>
```

The loader reads only this assignment; it never sources or executes the file.
Single/double quotes, an optional `export`, and trailing comments are accepted.
MergeSource already ignores `config/keys.env`. Keep the file private. You can
override it with `AOC_SESSION` in your environment, or `AOC_SESSION_FILE`
pointing to a file containing only the cookie value. Do not put the cookie
in a command argument or commit it to this repository.

`fetch YEAR DAY` requests `https://adventofcode.com/YEAR/day/DAY/input`
and saves the exact response bytes under `inputs/YEAR/dayDD.txt`. Existing
cached files are reused without authentication or network requests. There
are no automatic retries or polling. Invalid HTTP responses, login HTML,
redirects, empty downloads, and inputs above 32 MiB are rejected. A lock
prevents concurrent retrieval of the same input; completed downloads are
published atomically with private permissions. After an interrupted fetch,
remove the reported `.lock` file before retrying. To deliberately fetch a
replacement, move the cached input aside first.

`run YEAR DAY` uses the cache, otherwise imports the old
`src/YEAR/dayD/input.txt` if present, otherwise downloads the input. An
explicit `--input=PATH` uses that file directly without a download. Input
whitespace and trailing newlines are preserved. Inputs are not fetched at
configure/build time. Unreleased puzzles return a normal retrieval error.

For example input, create `inputs/YEAR/dayDD_example.txt` alongside the normal
input, then use `run YEAR DAY --example`. For example, `run 2024 1 --example`
reads `inputs/2024/day01_example.txt`. This works in the REPL and when calling
the executable directly, for both C and Go. A missing example file is an
error; example input is never downloaded or replaced with the normal input.
Choose either `--example` or `--input=PATH`; they cannot be combined.

New input caches and credentials are ignored by Git, following
[AoC's request to keep puzzle inputs out of repositories](https://adventofcode.com/about#faq_copying).
Historical tracked input files remain as they were; ignore rules do not
remove files already in Git history.

## Benchmarking and profiling

`bench` answers "how fast is it?", `profile` answers "where do I optimize?".
Both take the same year, day, `--lang`, `--example` and `--input` as `run`.

```text
bench 2025 1 --lang=go
bench 2024 1 --samples=15 --iterations=100
profile 2024 1
profile 2025 1 --lang=go --seconds=5
```

Measure C days in an optimized build. Debug timings include unoptimized code
and Nexus memory checks:

```sh
make aoc BUILD_TYPE=Release JOBS=2
```

| Option | Command | Meaning |
| --- | --- | --- |
| `--samples=N` | `bench` | timed batches, 1..1000, default 9 |
| `--iterations=N` | both | solves per batch (`bench`) or per profile; 0 picks it automatically (C profile: 1) |
| `--seconds=N` | Go `profile` | CPU sampling time, 1..60, default 3 |

|  | C | Go |
| --- | --- | --- |
| `bench` timer | Nexus monotonic clock, one warm-up solve, batches calibrated to at least 10 ms | `testing.B`, 100 ms per sample |
| measured scope | the solver call, input already loaded | the whole `main`, including reading the input |
| `bench` reports | median, mean, min, max per solve | the same, plus allocations and bytes per run |
| `profile` tool | Callgrind | CPU and heap pprof |
| hot spots | source lines and functions by instructions, with simulated cache and branch misses | source lines and functions by CPU samples |
| allocations | Nexus call sites per solve and unfreed count (Debug build) | source lines by sampled bytes |

Both discard what the solution prints, so use `run` to see answers.

Reading a profile:

- C numbers are executed instructions, not time. They repeat closely between
  runs, which makes them good for comparing two versions of a solver. Cache
  and branch misses come from Callgrind's model, not hardware counters.
- Profile Debug for allocation call sites and exact lines; confirm the hot
  spots with a Release profile, where inlined code is charged to the line it
  came from.
- Callgrind runs far slower than native code. Use a smaller `--input` if a
  day takes too long.
- Go samples are statistical. Raise `--seconds` if a line you expect is
  missing. A Go day reads its input inside `main`, so input I/O is part of
  every figure.

Each command writes a new directory under `.cache/measurements/` (override
with `AOC_MEASUREMENTS_DIR`) holding `summary.txt`, `metadata.json` (input
and binary hashes, revision, results or the failure) and the raw profiles:
`callgrind.out` opens in KCachegrind; `cpu.pprof` and `heap.pprof` open with
pprof. Nothing is overwritten or cleaned up automatically.

C profiling needs `valgrind` and `callgrind_annotate`. Go profiling uses an
installed `pprof`; if the Go installation lacks it, the first profile builds
it into `.cache/tools/` from the Go sources.

## C day layout

```text
aoc.h                                    solver contract and runner errors
src/a_repl.c                             Agora commands and native dispatch
solutions/2026/day01/a_y2026_day01.c       current-year day
solutions/2024/day01/a_y2024_day01.c       older-year day
templates/a_day.c.in                      new-day template
inputs/2024/day01.txt                     private cache, ignored
tools/aoc.py                             input/scaffold/Go boundary
tools/measure.py                          benchmarks and profiles
src/2025/day1/main.go                     original Go program
```

Use `new YEAR DAY` to create a formatted C file without overwriting existing
work. You can also run `python3 projects/advent-of-code/tools/aoc.py new YEAR DAY`
before building the executable. After creating a day, rebuild `aoc` from
MergeSource and restart the REPL. CMake discovers the day files and generates
the function registry; there is no hand-maintained switch or per-day target.
Years from 2015 through 9999 and days 1 through 25 are accepted, so historical
events retain their full day range.

Implement `aoc_yYYYY_dayDD_solve(const char *input, uint_large length, boolean example)`.
The input is borrowed for that invocation, NUL-terminated for convenience,
and also accompanied by its exact byte length. `example` is `TRUE` when using
`--example`, and `FALSE` for normal input or an explicit `--input=PATH`.
Use it to select parsing rules or constants that differ for example input.
The flag is preserved during benchmarking, calibration, and profiling.
The starting template creates an `AocRuntime`, times input parsing and both
parts, reports both answers, and destroys the runtime with timing and memory
reports. Fill in the TODO sections and change the final return to
`NEXUS_PROGRAM_ERROR_SUCCESS()` when both parts work. Until then, the zero
answers are placeholders and the solver returns an explicit unimplemented error.

CMake supplies `AOC_DAY` from the validated solution path.
`aoc_runtime_create()` stores it automatically, so report answers with
`aoc_runtime_result_report(&runtime, 1, "%llu", (unsigned long long)part1)`
and the equivalent call for part 2. There is no day argument to copy or update.
Return a Nexus success/error pointer and release scratch memory before
destroying the runtime; repeated runs must start fresh. See [aoc.h](aoc.h)
for the contract. No puzzle solutions are generated by the scaffolder.

After C edits, format touched files and run MergeSource's exact compiler and
clang-tidy validation procedure:

```sh
make configure
python3 tools/scripts/check_c_changes.py projects/advent-of-code/src/a_repl.c projects/advent-of-code/solutions
```

## Existing Go solutions

The imported tree contains 2025 days 1 through 12. A new legacy Go day can
live at `src/YEAR/dayD/` with `main.go` and `go.mod`; it is discovered by
`list` without recompiling C. C solutions for older years use `solutions/`.

Go is needed only when running Go days. The launcher creates a temporary
Go workspace containing the selected day's module and the local modules under
`libs/`, builds with at most two compiler jobs, then runs the result with the
original day directory as its working directory. The runner does not read the
root `go.work`; that file lets your editor resolve imports, so list a new Go
day there too. The current days need only the checked-in `libs/aoc_shared`
module.

The earlier standalone tooling (shell scripts, the Go orchestrator and input
downloader, the old library submodules and vendored dependencies) was removed
when this repository became a MergeSource submodule; Git history keeps it.

`aoc_shared` honors `AOC_INPUT_FILE`, set by the runner, for all its input
accessors, including the old sample-input accessors. Thus the runner selects
the input consistently even for days with hardcoded test-mode switches.
Direct Go invocations without that variable retain their old filename
behavior. Go output and its original algorithms are preserved; a failed
build or solution is reported to the REPL. Cached Go compiler data lives in
`.cache/`; no Go binaries are built as CMake targets.

Requires Python 3.10+, the MergeSource Nexus/Echo/Blaze/Agora libraries, CMake,
clang-format for `new`, and Go 1.25+ for the imported Go days. Go toolchain
auto-download is disabled; install a sufficiently recent local Go version.

## Validation

```sh
make build_aoc JOBS=2
cmake --build build/Debug --target aoc_measure_test_runner --parallel 2
ctest --test-dir build/Debug -R '^aoc_' --output-on-failure
```

The runner suite checks offline input transactions, credential validation,
scaffolding, CLI errors, REPL recovery/quoting, and an actual Go day using
synthetic input. The measurement suite checks both languages' benchmarks and
profiles on a synthetic C day and a real Go day. Network responses are mocked;
neither downloads your personal input. Design rationale is captured in the
proposed [0001 multi-year runner](adr/0001-multiyear-runner.md) and
[0002 measurement backends](adr/0002-measurement-backends.md) decisions.
