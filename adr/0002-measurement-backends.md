# 0002. Measurement backends

## Status

Proposed; draft for Mr. Hoorn to finalize.

## Context and Problem Statement

The runner needs to time a day's solution and show where to optimize it, for C
days compiled into `aoc` and for standalone Go programs. A single solve often
lasts microseconds, and the development machine is a Xen virtual machine.

## Decision Drivers

Point at source lines, not only functions. Give repeatable figures for short
solvers. Keep instrumentation out of the timed code. Leave the day contract and
the existing Go programs unchanged.

## Considered Options

- Native timing for benchmarks; Callgrind for C profiles and pprof for Go.
- `perf record` for C profiles (and optionally Go).
- Timers and counters compiled into the runner and the solvers.

## Decision Outcome

Time C solvers with the Nexus monotonic clock and Go programs with
`testing.B`. Profile C with Callgrind, collecting only inside the solver, and
Go with the runtime's CPU and heap profiles. Report C allocation call sites
from the difference between two Nexus memory summaries around the solve.
Callgrind's deterministic per-line counts decided the C backend.

### Pros and Cons of the Options

Callgrind and pprof: exact C attribution even for one short solve, simulated
cache and branch events without counter access, standard raw formats. Callgrind
is many times slower than native code, counts instructions rather than time,
and its cache model is not this CPU.

`perf record`: real cycles at near-native speed. It samples, so a microsecond
solver needs many repetitions, and counter support depends on the hypervisor
and kernel settings; on this machine some events are reported unsupported.

Compiled-in instrumentation: no external tools and exact allocation or phase
data. It changes what is measured and requires edits to every solver.

## Consequences

C profiling depends on Valgrind, and Go profiling on pprof. C and Go figures
are not comparable: different scopes (solver call versus whole `main`) and
different units (instructions versus sampled time). C allocation call sites
exist only in Debug builds, where instruction counts include Nexus checks.
Hardware-counter measurement remains open for a later decision.

## Related Decisions

Related to [0001-multiyear-runner](./0001-multiyear-runner.md).
