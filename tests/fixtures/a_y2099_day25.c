#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2099_day25_solve;

NexusError *aoc_y2099_day25_solve(const char *input, uint_large length, boolean example) {
  uint64          *storage;
  volatile uint64 *value;
  uint64           result;
  uint32           iteration;

  (void)example;

  /* Lets the tests exercise a failing solver without depending on an unfinished puzzle day. */
  if (length != 0 && input[0] == '!') {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "fixture failure requested");
  }

  /* One allocation per solve gives the profiler a call site to report. */
  storage = (uint64 *)nexus_memory_allocate(NEXUS_SIZEOF(*storage));
  value   = storage;
  *value  = length;

  if (length != 0) {
    *value += (uint64)(byte)input[0];
  }

  for (iteration = 0; iteration < 10000; ++iteration) {
    *value = (*value * 1664525u) + 1013904223u;
  }

  result = *value;
  nexus_memory_deallocate(storage);

  return nexus_stdio_stdout_write_formatted("fixture %llu\n", (unsigned long long)result);
}
