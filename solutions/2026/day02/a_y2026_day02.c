#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day02_solve;

/* r, o, y, g, b, v */
static const uint8 distances[6][6] = {
    {
        6,
        1,
        2,
        3,
        4,
        5,
    },
    {
        5,
        6,
        1,
        2,
        3,
        4,
    },
    {
        4,
        5,
        6,
        1,
        2,
        3,
    },
    {
        3,
        4,
        5,
        6,
        1,
        2,
    },
    {
        2,
        3,
        4,
        5,
        6,
        1,
    },
    {
        1,
        2,
        3,
        4,
        5,
        6,
    },
};

static uint64 aoc_process(char last, char current, uint64 *amounts) {
  uint8 last_id;
  uint8 current_id;

  switch (last) {
  case 'r':
    last_id = 0;
    break;
  case 'o':
    last_id = 1;
    break;
  case 'y':
    last_id = 2;
    break;
  case 'g':
    last_id = 3;
    break;
  case 'b':
    last_id = 4;
    break;
  case 'v':
    last_id = 5;
    break;
  default:
    NEXUS_PROGRAM_PANIC("unreachable, char '%c'", last);
  }

  switch (current) {
  case 'r':
    current_id = 0;
    break;
  case 'o':
    current_id = 1;
    break;
  case 'y':
    current_id = 2;
    break;
  case 'g':
    current_id = 3;
    break;
  case 'b':
    current_id = 4;
    break;
  case 'v':
    current_id = 5;
    break;
  default:
    NEXUS_PROGRAM_PANIC("unreachable, char '%c'", current);
  }

  amounts[last_id]++;
  return distances[last_id][current_id];
}

NexusError *aoc_y2026_day02_solve(const char *input, uint_large length, boolean example) {
  AocRuntime runtime;

  uint_large input_cursor;
  uint8      i;

  uint64 part1;
  uint64 part2;

  uint64 amounts[6];

  (void)example;

  part1 = 0;
  part2 = 0;

  runtime = aoc_runtime_create();

  nexus_memory_object_clear(amounts);

  aoc_runtime_timing_start(&runtime, "Parts");

  input_cursor = 0;
  {
    char last = 'r';
    for (;;) {
      char current;
      if (input_cursor >= length) {
        break;
      }

      current = input[input_cursor];
      input_cursor++;

      if (!(current == 'r' || current == 'o' || current == 'y' || current == 'g' || current == 'b' || current == 'v')) {
        continue;
      }

      part1 += aoc_process(last, current, amounts);
      last = current;
    }

    {
      uint8 loss;

      loss = 0;

      for (i = 0; i < 6; i++) {
        part2 += amounts[i] * 6;

        if (amounts[i] > 0 && i > 0 && (6 - i) > loss) {
          loss = 6 - i;
        }
      }

      part2 -= loss;
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
