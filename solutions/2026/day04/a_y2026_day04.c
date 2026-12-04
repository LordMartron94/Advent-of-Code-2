#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day04_solve;

static uint_large aoc_y2026_day04_barcode_instruction_count(const char *barcode, uint_large length, char wildcard) {
  typedef struct BarcodeWord {
    uint64 concrete;
    uint64 planes[8];
  } BarcodeWord;

  enum {
    DISTANCE_UNKNOWN,
    DISTANCE_VALID,
    DISTANCE_CONFLICT
  };

  BarcodeWord local_words[5];
  uint8       local_distances[256];
  uint8       color_codes[256] = {0};

  BarcodeWord *words;
  uint8       *distances;

  uint_large word_count;
  uint_large index;
  uint_large period;
  uint_large distance;

  uint32 color_count;
  uint32 plane_count;

  if (length <= 1) {
    return length;
  }

  word_count = ((length - 1) / 64) + 1;
  words      = local_words;
  distances  = local_distances;

  if (length > 256) {
    words     = (BarcodeWord *)nexus_memory_allocate((word_count + 1) * NEXUS_SIZEOF(*words));
    distances = (uint8 *)nexus_memory_allocate(length * NEXUS_SIZEOF(*distances));
  }

  nexus_memory_bytes_clear(words, (word_count + 1) * NEXUS_SIZEOF(*words));
  nexus_memory_bytes_clear(distances, length * NEXUS_SIZEOF(*distances));

  color_count = 0;
  plane_count = 0;

  /* Encode concrete colors as dense IDs. */

  for (index = 0; index < length; index++) {
    uint8  color;
    uint32 code;
    uint32 plane;
    uint64 bit;

    if (barcode[index] == wildcard) {
      continue;
    }

    color = (uint8)barcode[index];

    if (color_codes[color] == 0) {
      color_codes[color] = (uint8)++color_count;

      if (color_count == (1U << plane_count)) {
        plane_count++;
      }
    }

    code = color_codes[color];
    bit  = (uint64)1 << (index % 64);

    words[index / 64].concrete |= bit;

    for (plane = 0; code != 0; plane++, code >>= 1) {
      if (code & 1U) {
        words[index / 64].planes[plane] |= bit;
      }
    }
  }

  /*
  A period is invalid if any positive multiple of it
  constitutes a conflicting distance.
  */

  for (period = 1; period < length && color_count > 1; period++) {
    boolean valid;

    valid = TRUE;

    for (distance = period; distance < length;) {

      /* Compute each distance at most once. */

      if (distances[distance] == DISTANCE_UNKNOWN) {
        uint_large word_index;
        uint_large word_offset;
        uint32     bit_offset;
        uint_large comparison_word_count;

        word_offset           = distance / 64;
        bit_offset            = (uint32)(distance % 64);
        comparison_word_count = ((length - distance - 1) / 64) + 1;

        distances[distance] = DISTANCE_VALID;

        for (word_index = 0; word_index < comparison_word_count; word_index++) {
          const BarcodeWord *left;
          const BarcodeWord *right;

          uint64 concrete;
          uint64 overlap;
          uint32 plane;

          left  = &words[word_index];
          right = &words[word_index + word_offset];

          concrete = right->concrete >> bit_offset;

          if (bit_offset != 0) {
            concrete |= right[1].concrete << (64 - bit_offset);
          }

          overlap = left->concrete & concrete;

          if (overlap == 0) {
            continue;
          }

          /* Check whether any concrete colors differ. */

          for (plane = 0; plane < plane_count; plane++) {
            uint64 shifted;

            shifted = right->planes[plane] >> bit_offset;

            if (bit_offset != 0) {
              shifted |= right[1].planes[plane] << (64 - bit_offset);
            }

            if ((left->planes[plane] ^ shifted) & overlap) {
              distances[distance] = DISTANCE_CONFLICT;
              break;
            }
          }

          if (distances[distance] == DISTANCE_CONFLICT) {
            break;
          }
        }
      }

      if (distances[distance] == DISTANCE_CONFLICT) {
        valid = FALSE;
        break;
      }

      if (period >= length - distance) {
        break;
      }

      distance += period;
    }

    if (valid) {
      break;
    }
  }

  if (words != local_words) {
    nexus_memory_deallocate(distances);
    nexus_memory_deallocate(words);
  }

  return period;
}

NexusError *aoc_y2026_day04_solve(const char *input, uint_large length, boolean example) {
  AocRuntime runtime;

  uint_large input_cursor;

  const char *line_start;
  uint_large  line_size;

  uint64 part1;
  uint64 part2;

  (void)example;

  part1 = 0;
  part2 = 0;

  runtime = aoc_runtime_create();

  aoc_runtime_timing_start(&runtime, "Input Parsing & Task 1");

  /* 
  Problem statement: Identify per barcode (line) the largest repeating patterns.
  Crucially, the number of colors in the pattern matches as well. So you effectively want the patterns with the fewest colors.
  */

  input_cursor = 0;
  line_start   = input;
  line_size    = 0;

  for (;;) {
    if (input_cursor == length || input[input_cursor] == '\n' || input[input_cursor] == '\r') {

      if (line_size != 0) {
        part1 += aoc_y2026_day04_barcode_instruction_count(line_start, line_size, '?');
      }

      if (input_cursor == length) {
        break;
      }

      line_start = &input[input_cursor + 1];
      line_size  = 0;
    } else {
      line_size++;
    }

    input_cursor++;
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
