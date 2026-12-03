#include <nexus.h>
#include <blaze.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day03_solve;

NexusError *aoc_y2026_day03_solve(const char *input, uint_large length, boolean example) {
  AocRuntime runtime;

  NexusDataList *elements;
  BMatrixNdu8    matrix;
  BMathStatus    matrix_status;

  uint32 rows;
  uint32 columns;
  uint32 row_width;

  uint_large input_cursor;
  uint8      value;
  char       character;

  uint64 part1;
  uint64 part2;

  (void)example;

  part1 = 0;
  part2 = 0;

  runtime = aoc_runtime_create();

  aoc_runtime_timing_start(&runtime, "Input Parsing");

  elements = nexus_data_list_create(NEXUS_SIZEOF(uint8), 0);

  rows      = 0;
  columns   = 0;
  row_width = 0;

  for (input_cursor = 0; input_cursor < length; ++input_cursor) {
    character = input[input_cursor];

    if (character == '\r')
      continue;

    if (character == '\n') {
      if (rows == 0)
        columns = row_width;

      if (row_width != columns)
        NEXUS_PROGRAM_PANIC("Inconsistent matrix row width");

      rows++;
      row_width = 0;
      continue;
    }

    if (character != '#' && character != '.')
      NEXUS_PROGRAM_PANIC("Unexpected input character");

    value = character == '#' ? TRUE : FALSE;

    nexus_data_list_append(elements, &value);
    row_width++;
  }

  /* Account for a final row without a trailing newline. */
  if (row_width > 0) {
    if (rows == 0)
      columns = row_width;

    if (row_width != columns)
      NEXUS_PROGRAM_PANIC("Inconsistent matrix row width");

    ++rows;
  }

  matrix_status =
      blaze_matrixndu8_view_make((uint8 *)nexus_data_list_data_get(elements), rows, columns, columns, nexus_data_list_length_get(elements), &matrix);

  NEXUS_PROGRAM_ASSERT_ALWAYS(matrix_status == BMS_SUCCESS, "Failed to construct matrix view");

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1");

  {
    uint32 x;
    uint32 y;
    uint32 distance;

    /* We treat each TRUE cell as a potential grid-corner (top-left) and check the other three corners. */
    /* This approach means we have a time complexity of (O(R * C * min(R,C))) */
    /* Can be optimized if necessary by for example bitwise operations, but for now this works. */
    for (y = 0; y < matrix.rows; y++) {
      for (x = 0; x < matrix.columns; x++) {
        if (!matrix.elements[(y * matrix.row_stride) + x])
          continue;

        for (distance = 1; distance < matrix.rows - y && distance < matrix.columns - x; distance++) {
          if (matrix.elements[(y * matrix.row_stride) + x + distance] && matrix.elements[((y + distance) * matrix.row_stride) + x] &&
              matrix.elements[((y + distance) * matrix.row_stride) + x + distance]) {
            part1++;
          }
        }
      }
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 2");

  {
    uint32 x;
    uint32 y;
    uint32 dx;
    uint32 dy;

    /* Treat each TRUE cell as the uppermost corner of a potential square. */
    /* Construct perpendicular vectors (dx, dy) and (-dy, dx). */
    /* Time complexity: O(n^4) for a square matrix. */
    for (y = 0; y < matrix.rows; y++) {
      for (x = 0; x < matrix.columns; x++) {
        if (!matrix.elements[(y * matrix.row_stride) + x])
          continue;

        for (dx = 1; dx < matrix.columns - x && dx < matrix.rows - y; dx++) {
          for (dy = 0; dy <= x && dy < matrix.rows - y - dx; dy++) {
            if (matrix.elements[((y + dy) * matrix.row_stride) + x + dx] && matrix.elements[((y + dx) * matrix.row_stride) + x - dy] &&
                matrix.elements[((y + dx + dy) * matrix.row_stride) + x + dx - dy]) {
              part2++;
            }
          }
        }
      }
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  nexus_data_list_destroy(elements);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}