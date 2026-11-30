#pragma once

#include <nexus.h>

#define AOC_ERROR_LIBRARY  NEXUS_PROGRAM_ERROR_LIBRARY_IDENTIFIER_CREATE('A', 'O', 'C', 'S')
#define AOC_ERROR_FACILITY NEXUS_PROGRAM_ERROR_FACILITY_IDENTIFIER_CREATE('R', 'U', 'N', 'R')
#define AOC_ERROR_LIST(X, library, facility)                                                                                                         \
  X(AOC_ERROR_ARGUMENT, 0u, 1u, library, facility)                                                                                                   \
  X(AOC_ERROR_CHILD, 0u, 2u, library, facility)                                                                                                      \
  X(AOC_ERROR_INPUT, 0u, 3u, library, facility)                                                                                                      \
  X(AOC_ERROR_UNIMPLEMENTED, 0u, 4u, library, facility)

NEXUS_ERROR_FACILITY_DEFINE(AocError, AOC_ERROR_LIBRARY, AOC_ERROR_FACILITY, AOC_ERROR_LIST)

/*
Summary: solves both parts of one day and writes answers through Nexus stdio.
Params:
  input   borrowed, NUL-terminated bytes, with the original whitespace preserved
  length  byte count excluding the appended NUL; may be zero
Ownership: input expires on return; release any solver-owned scratch before returning.
Errors: return Nexus success or an explicit error, including UNIMPLEMENTED for a stub.
Thread-safety: invoked synchronously on the REPL thread; do not retain mutable state.
*/
typedef NexusError *AocSolverFn(const char *input, uint_large length);
