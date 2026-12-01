#include <nexus.h>
#include <blaze.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day01_solve;

static int32 aoc_uint16_compare(const void *left, const void *right, void *user_data) {
  uint16 a = *(const uint16 *)left;
  uint16 b = *(const uint16 *)right;

  if (a > b) {
    return 1;
  }

  if (a < b) {
    return -1;
  }

  (void)user_data;
  return 0;
}

NexusError *aoc_y2026_day01_solve(const char *input, uint_large length, boolean example) {
  AocRuntime runtime;

  NexusDataList *ids; /* uint16 */

  uint_large input_cursor;

  uint64 part1;
  uint64 part2;

  (void)example;

  part1 = 0;
  part2 = 0;

  runtime = aoc_runtime_create();

  ids = nexus_data_list_create(NEXUS_SIZEOF(uint32), 64);

  aoc_runtime_timing_start(&runtime, "Input Parsing");

  input_cursor = 0;
  for (;;) {
    uint16 *id = (uint16 *)nexus_data_list_append_uninitialized(ids);

    if (example) {
      (void)nexus_strings_string_to_uint16_sized(&input[input_cursor], 2, id);
      input_cursor += 3; /* id + newline */
    } else {
      (void)nexus_strings_string_to_uint16_sized(&input[input_cursor], 3, id);
      input_cursor += 4; /* id + newline */
    }

    if (input_cursor >= length) {
      break;
    }
  }

  {
    uint_large count = nexus_data_list_length_get(ids);
    uint16     first = *(uint16 *)nexus_data_list_at(ids, 0);
    uint16     last  = *(uint16 *)nexus_data_list_at(ids, count - 1);

    echo_debug(runtime.log_context, "%llu ids, [%d..%d]", count, first, last);
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1");

  nexus_data_list_sort(ids, aoc_uint16_compare, NULL);

  {
    uint_large  i;
    uint_large  count                 = nexus_data_list_length_get(ids);
    BVector3u16 top_three             = blaze_vector3u16_make(0, 0, 0);
    BVector3u16 top_three_occurrences = blaze_vector3u16_make(0, 0, 0);
    uint16      old_value             = 0;
    uint16      occurrences           = 0;

    for (i = 0; i < count; i++) {
      uint16 value = *(uint16 *)nexus_data_list_at(ids, i);

      if (old_value != value) {
        /*echo_debug(runtime.log_context, "Finished value %d with occurrences %d", old_value, occurrences);*/

        /* Check for the old value occurrences. */
        if (occurrences > top_three_occurrences.x) {
          top_three.z             = top_three.y;
          top_three_occurrences.z = top_three_occurrences.y;
          top_three.y             = top_three.x;
          top_three_occurrences.y = top_three_occurrences.x;
          top_three.x             = old_value;
          top_three_occurrences.x = occurrences;
        } else if (occurrences > top_three_occurrences.y) {
          top_three.z             = top_three.y;
          top_three_occurrences.z = top_three_occurrences.y;
          top_three.y             = old_value;
          top_three_occurrences.y = occurrences;
        } else if (occurrences > top_three_occurrences.z) {
          top_three.z             = old_value;
          top_three_occurrences.z = occurrences;
        }

        old_value   = value;
        occurrences = 1; /* 1 occurrence for the new value */
      } else {
        occurrences++;
      }
    }

    part1 = (uint64)top_three.x * top_three.y * top_three.z;
    echo_debug(runtime.log_context, "Top Occurrences: {%d:%d}, {%d:%d}, {%d:%d}", top_three.x, top_three_occurrences.x, top_three.y,
               top_three_occurrences.y, top_three.z, top_three_occurrences.z);
  }

  aoc_runtime_timing_stop(&runtime);
  aoc_runtime_timing_start(&runtime, "Part 2");

  {
    uint_large  scanned;
    uint_large  count                    = nexus_data_list_length_get(ids);
    BVector3u16 bottom_three             = blaze_vector3u16_make(UINT16_MAX_VAL, UINT16_MAX_VAL, UINT16_MAX_VAL);
    BVector3u16 bottom_three_occurrences = blaze_vector3u16_make(UINT16_MAX_VAL, UINT16_MAX_VAL, UINT16_MAX_VAL);
    uint16      old_value                = 0;
    uint16      occurrences              = 0;

    scanned = 0;

    for (;;) {
      uint16 value = 0;

      if (scanned < count) {
        value = *(uint16 *)nexus_data_list_at(ids, scanned);
      }

      /* Initialize the first segment. */
      if (scanned == 0) {
        if (count == 0) {
          break;
        }

        old_value   = value;
        occurrences = 1;
      } else if (scanned >= count || old_value != value) {
        /*echo_debug(runtime.log_context, "Finished value %d with occurrences %d", old_value, occurrences);*/

        /* Check for the old value occurrences. */
        if (occurrences < bottom_three_occurrences.x) {
          bottom_three.z             = bottom_three.y;
          bottom_three_occurrences.z = bottom_three_occurrences.y;
          bottom_three.y             = bottom_three.x;
          bottom_three_occurrences.y = bottom_three_occurrences.x;
          bottom_three.x             = old_value;
          bottom_three_occurrences.x = occurrences;
        } else if (occurrences < bottom_three_occurrences.y) {
          bottom_three.z             = bottom_three.y;
          bottom_three_occurrences.z = bottom_three_occurrences.y;
          bottom_three.y             = old_value;
          bottom_three_occurrences.y = occurrences;
        } else if (occurrences < bottom_three_occurrences.z) {
          bottom_three.z             = old_value;
          bottom_three_occurrences.z = occurrences;
        }

        /* Exit after processing the last segment. */
        if (scanned >= count) {
          break;
        }

        old_value   = value;
        occurrences = 1; /* 1 occurrence for the new value */
      } else {
        occurrences++;
      }

      scanned++;
    }

    part2 = (uint64)bottom_three.x * bottom_three.y * bottom_three.z;
    echo_debug(runtime.log_context, "Bottom Occurrences: {%d:%d}, {%d:%d}, {%d:%d}", bottom_three.x, bottom_three_occurrences.x, bottom_three.y,
               bottom_three_occurrences.y, bottom_three.z, bottom_three_occurrences.z);
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  nexus_data_list_destroy(ids);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
