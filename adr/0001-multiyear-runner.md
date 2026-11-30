# 0001. Multiyear runner

## Status

Proposed; draft for Mr. Hoorn to finalize.

## Context and Problem Statement

The repository holds independent Go day programs. The next event will be
implemented in C, with one Agora REPL selecting any historical year/day.
Input retrieval must work for either language and preserve local files.

## Decision Drivers

Keep C solutions in one native target with a small borrowed-input contract.
Keep existing Go algorithms usable without porting them or binding Go into C.
Keep authentication, network failures, and build subprocesses outside solver
execution. Preserve exact input bytes and reuse downloads without requests.

## Considered Options

- A C/Agora executable with native C callbacks and a Python boundary for
  HTTP, scaffolding, and standalone Go processes.
- Implement the download and Go orchestration directly in the C executable,
  including a TLS-capable HTTP dependency.

## Decision Outcome

Use one `aoc` target linked to Agora. CMake discovers year/day C sources and
generates a native callback registry. A single owned Python tool handles
network retrieval and Go subprocesses. Inputs live in an ignored year/day
cache. The C runner owns the loaded buffer; each solver borrows it until
return and owns any scratch it allocates. Both parts run in one invocation.

### Pros and Cons of the Options

The Python boundary uses the standard library's authenticated HTTPS client,
keeps credentials out of child argument vectors, and confines Go workspace
compatibility to one file. The native executable still depends on an
installed Python interpreter and the checkout for these operations.

Doing everything in C would remove the Python runtime requirement and could
support a more self-contained deployment. It would add HTTP/TLS integration
and substantially more credential/cache/process code to a local puzzle tool.
Those costs do not improve puzzle execution, which stays native either way.

## Consequences

C day additions require rebuilding and restarting the executable; Go day
discovery is dynamic. Language choice is explicit when requested, otherwise
C wins. An unimplemented C stub therefore does not silently fall back to Go.
Python and Go failures are command errors and leave the REPL alive. Solvers
are trusted in-process code: a C solver assertion/crash ends the REPL.

The standalone Go runner and its helper tooling are removed; the Go day
programs are unchanged. The shared Go input accessors accept the runner's
selected file while preserving their old behavior outside it.
Historical tracked inputs are retained; new downloads are private and ignored.
No answer submission or puzzle solving is automated.
