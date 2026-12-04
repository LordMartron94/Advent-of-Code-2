#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day04_solve;

/*
Summary: determines the shortest repeating pattern capable of reproducing a barcode.

Description:
  Line separators are ignored entirely, allowing multiple lines to be treated
  as one continuous barcode. Wildcards occupy positions but impose no color
  constraints.

  Every concrete color is encoded as a unique binary identifier distributed
  across several bitplanes. This allows 64 barcode positions to be compared
  simultaneously through bitwise operations.

  A period p is valid if and only if no two different concrete colors occur
  at positions whose distance is a positive multiple of p.

  Conflicting distances are computed lazily and cached, allowing subsequent
  candidate periods to reuse previously computed results.

Complexity:
  Time:  O(n^2 * log(k) / 64 + n * log(n)) worst case, with fixed alphabet size.
  Space: O(n) for a byte-valued alphabet.

  n = logical barcode length.
  k = number of distinct concrete colors.
*/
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

  uint_large barcode_length;
  uint_large barcode_index;
  uint_large word_count;
  uint_large index;
  uint_large period;
  uint_large distance;

  uint32 color_count;
  uint32 plane_count;

  /*
  Determine the logical barcode length.

  Line separators are formatting characters, not barcode positions.
  Wildcards, however, must be included in the logical length.
  */

  barcode_length = 0;

  for (barcode_index = 0; barcode_index < length; barcode_index++) {
    if (barcode[barcode_index] != '\n' && barcode[barcode_index] != '\r') {
      barcode_length++;
    }
  }

  if (barcode_length <= 1) {
    return barcode_length;
  }

  /*
  Each BarcodeWord represents 64 consecutive logical barcode positions.

  An additional zeroed sentinel word allows shifted comparisons to read
  across word boundaries without requiring a separate bounds check.

  Small barcodes use stack storage to avoid unnecessary allocations.
  */

  word_count = ((barcode_length - 1) / 64) + 1;
  words      = local_words;
  distances  = local_distances;

  if (barcode_length > 256) {
    words     = (BarcodeWord *)nexus_memory_allocate((word_count + 1) * NEXUS_SIZEOF(*words));
    distances = (uint8 *)nexus_memory_allocate(barcode_length * NEXUS_SIZEOF(*distances));
  }

  nexus_memory_bytes_clear(words, (word_count + 1) * NEXUS_SIZEOF(*words));
  nexus_memory_bytes_clear(distances, barcode_length * NEXUS_SIZEOF(*distances));

  color_count = 0;
  plane_count = 0;
  index       = 0;

  /*
  Encode concrete colors as dense binary identifiers.

  For example, six distinct colors can be represented using three bitplanes:

    Color    ID    Plane 2    Plane 1    Plane 0
      A       1       0          0          1
      B       2       0          1          0
      C       3       0          1          1
      D       4       1          0          0
      E       5       1          0          1
      F       6       1          1          0

  A separate concrete mask indicates whether each position contains a
  known color. Wildcards leave this bit unset.

  Eight bitplanes accommodate the entire byte-valued character space,
  while plane_count tracks how many actually need to be compared.
  */

  for (barcode_index = 0; barcode_index < length; barcode_index++) {
    char       character;
    uint8      color;
    uint32     code;
    uint32     plane;
    uint64     bit;
    uint_large word_index;

    character = barcode[barcode_index];

    /*
    Line separators consume no logical barcode position.
    */

    if (character == '\n' || character == '\r') {
      continue;
    }

    word_index = index / 64;
    bit        = (uint64)1 << (index % 64);

    index++;

    /*
    Wildcards consume a logical position, but leave the corresponding
    concrete bit unset so that they cannot introduce conflicts.
    */

    if (character == wildcard) {
      continue;
    }

    color = (uint8)character;

    /*
    Assign previously unseen colors a unique identifier.

    Increase the number of active bitplanes whenever the identifier
    can no longer be represented by the existing planes.
    */

    if (color_codes[color] == 0) {
      color_codes[color] = (uint8)++color_count;

      if (color_count == (1U << plane_count)) {
        plane_count++;
      }
    }

    code = color_codes[color];

    words[word_index].concrete |= bit;

    for (plane = 0; code != 0; plane++, code >>= 1) {
      if (code & 1U) {
        words[word_index].planes[plane] |= bit;
      }
    }
  }

  /*
  Search candidate periods in ascending order.

  For a repeating pattern of length p, positions i and j correspond
  to the same instruction whenever:

    i % p == j % p

  Equivalently:

    (j - i) % p == 0

  Therefore, a candidate period is invalid if any positive multiple
  of that period is a distance at which two concrete colors differ.

  Checking only distance p would be insufficient because wildcards
  can conceal conflicts between non-adjacent repetitions.

  Example: A?B

  Distance 1 contains no conflicts, but distance 2 does.
  Consequently, period 1 is invalid.

  If there is at most one distinct concrete color, period 1 is
  automatically valid and no comparisons are necessary.
  */

  for (period = 1; period < barcode_length && color_count > 1; period++) {
    boolean valid;

    valid = TRUE;

    for (distance = period; distance < barcode_length;) {

      /*
      Compute each distance at most once.

      Whether two concrete colors conflict at a particular distance
      is independent of the candidate period being tested.
      */

      if (distances[distance] == DISTANCE_UNKNOWN) {
        uint_large word_index;
        uint_large word_offset;
        uint32     bit_offset;
        uint_large comparison_word_count;

        /*
        Decompose the distance into a whole-word displacement and
        an intra-word displacement.

        Only positions for which a corresponding position exists
        at the given distance need to be examined.
        */

        word_offset           = distance / 64;
        bit_offset            = (uint32)(distance % 64);
        comparison_word_count = ((barcode_length - distance - 1) / 64) + 1;

        distances[distance] = DISTANCE_VALID;

        for (word_index = 0; word_index < comparison_word_count; word_index++) {
          const BarcodeWord *left;
          const BarcodeWord *right;

          uint64 concrete;
          uint64 overlap;
          uint32 plane;

          left  = &words[word_index];
          right = &words[word_index + word_offset];

          /*
          Align the displaced concrete mask with the current word.

          If the displacement is not word-aligned, combine bits from
          two consecutive words to reconstruct the shifted word.

          The zeroed sentinel word makes the final boundary safe.
          */

          concrete = right->concrete >> bit_offset;

          if (bit_offset != 0) {
            concrete |= right[1].concrete << (64 - bit_offset);
          }

          /*
          Intersect the concrete masks.

          A comparison is meaningful only where both positions
          contain concrete colors. Positions containing one or
          more wildcards are excluded.
          */

          overlap = left->concrete & concrete;

          if (overlap == 0) {
            continue;
          }

          /*
          Compare the corresponding color identifiers bitplane
          by bitplane.

          XOR identifies differing identifier bits.
          AND restricts those differences to concrete positions.

          A nonzero result therefore means that at least one pair
          of concrete colors differs at the given distance.

          Each comparison examines 64 positions simultaneously.
          */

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

      /*
      A single conflicting distance that is a multiple of the
      candidate period is sufficient to invalidate that period.
      */

      if (distances[distance] == DISTANCE_CONFLICT) {
        valid = FALSE;
        break;
      }

      /*
      Advance to the next multiple of the candidate period.

      Check before addition to prevent integer overflow and avoid
      examining distances outside the logical barcode.
      */

      if (period >= barcode_length - distance) {
        break;
      }

      distance += period;
    }

    /*
    Since candidate periods are examined in ascending order,
    the first valid period is necessarily the shortest.

    The full logical barcode length is always a valid fallback:
    repeating it once introduces no conflicting positions.
    */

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

  aoc_runtime_timing_start(&runtime, "Task 2");

  part2 = aoc_y2026_day04_barcode_instruction_count(input, length, '?');

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, 1, "%llu", part1);
  aoc_runtime_result_report(&runtime, 1, 2, "%llu", part2);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
