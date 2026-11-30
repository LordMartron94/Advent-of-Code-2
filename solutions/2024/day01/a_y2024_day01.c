#include <nexus.h>
#include <stddef.h>

#include "aoc.h"

extern AocSolverFn aoc_y2024_day01_solve;

static int32 aoc_uint32_compare(const void *left, const void *right, void *user_data) {
  uint32 a = *(const uint32 *)left;
  uint32 b = *(const uint32 *)right;

  if (a > b) {
    return 1;
  }

  if (a < b) {
    return -1;
  }

  (void)user_data;
  return 0;
}

NexusError *aoc_y2024_day01_solve(const char *input, uint_large length) {
  uint_large input_cursor;

  NexusDataList *left;  /* uint32 */
  NexusDataList *right; /* uint32 */

  AocRuntime runtime;

  uint64 part1;
  uint64 part2;

  runtime = aoc_runtime_create();

  left  = nexus_data_list_create(NEXUS_SIZEOF(uint32), 64);
  right = nexus_data_list_create(NEXUS_SIZEOF(uint32), 64);

  aoc_runtime_timing_start(&runtime, "Input parsing");

  input_cursor = 0;
  for (;;) {
    uint32 *line_left  = (uint32 *)nexus_data_list_append_uninitialized(left);
    uint32 *line_right = (uint32 *)nexus_data_list_append_uninitialized(right);

    (void)nexus_strings_string_to_uint32_sized(&input[input_cursor], 5, line_left);
    input_cursor += 8; /* Left + 3 spaces */
    (void)nexus_strings_string_to_uint32_sized(&input[input_cursor], 5, line_right);
    input_cursor += 6; /* Right + newline. */

    if (input_cursor >= length) {
      break;
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1");

  nexus_data_list_sort(left, aoc_uint32_compare, NULL);
  nexus_data_list_sort(right, aoc_uint32_compare, NULL);

  part1 = 0;
  {
    uint_large count = nexus_data_list_length_get(left);
    uint_large i;

    for (i = 0; i < count; i++) {
      uint32 *current_left  = (uint32 *)nexus_data_list_at(left, i);
      uint32 *current_right = (uint32 *)nexus_data_list_at(right, i);

      int32 difference = (int32)(*current_left) - (int32)(*current_right);
      if (difference < 0) {
        difference = -difference;
      }

      part1 += difference;
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 2");

  part2 = 0;
  {
    uint_large count = nexus_data_list_length_get(left);

    /*
    The performance property is that the two lists are sorted in the same (ascending) direction.

    Once a non-match is found, there can no longer be matches in the sorted list.
    There can also not be matched in the window prior to the last occurrence. 
    */

    uint32 left_scanned  = 0;
    uint32 right_scanned = 0;

    uint32 old_left                  = 0; /* There is no 0 in the data; a sentinel would be cleaner but more complex. */
    uint32 current_right_occurrences = 0;
    while (left_scanned < count) {
      uint32 current_left = *(uint32 *)nexus_data_list_at(left, left_scanned);
      left_scanned++;

      if (old_left != current_left) {
        /* A new left value enters. So we reset the right occurrences. */
        old_left                  = current_left;
        current_right_occurrences = 0;
      }

      while (right_scanned < count) {
        uint32 scan_right = *(uint32 *)nexus_data_list_at(right, right_scanned);

        if (current_left == scan_right) {
          current_right_occurrences++;
          right_scanned++;
        } else if (current_left > scan_right) {
          right_scanned++;
        } else {
          break;
        }
      }

      part2 += (uint64)current_left * current_right_occurrences;
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  nexus_data_list_destroy(left);
  nexus_data_list_destroy(right);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
