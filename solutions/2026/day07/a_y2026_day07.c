#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day07_solve;

typedef struct Day07Location {
  real64 x;
  real64 y;
} Day07Location;

typedef struct Day07ResolvePath {
  const char                    *line;
  const struct Day07ResolvePath *parent;
} Day07ResolvePath;

static boolean day07_text_equals(const char *left, const char *right, uint_large length) {
  uint_large i;

  for (i = 0; i < length; i++) {
    if (left[i] != right[i])
      return FALSE;
  }

  return TRUE;
}

static const char *day07_character_find(const char *cursor, const char *end, char character) {
  while (cursor < end) {
    if (*cursor == character)
      return cursor;

    cursor++;
  }

  return NULL;
}

static boolean day07_text_consume(const char **cursor, const char *end, const char *text) {
  uint_large length;

  length = (uint_large)nexus_strings_string_length_get(text);

  if ((uint_large)(end - *cursor) < length)
    return FALSE;

  if (!day07_text_equals(*cursor, text, length))
    return FALSE;

  *cursor += length;

  return TRUE;
}

static boolean day07_number_read(const char **cursor, const char *end, real64 *result) {
  const char *position;
  real64      value;
  boolean     negative;

  position = *cursor;
  value    = 0.0;
  negative = FALSE;

  if (position < end && (*position == '+' || *position == '-')) {
    negative = (*position == '-');
    position++;
  }

  if (position == end || *position < '0' || *position > '9')
    return FALSE;

  while (position < end && *position >= '0' && *position <= '9') {
    value = (value * 10.0) + (real64)(*position - '0');
    position++;
  }

  *result = negative ? -value : value;
  *cursor = position;

  return TRUE;
}

static boolean day07_location_resolve(const char *input, const char *end, const char *name, uint_large name_length, const Day07ResolvePath *parent,
                                      Day07Location *result) {
  const char             *line;
  const char             *line_end;
  const char             *cursor;
  const char             *separator;
  const char             *first_name;
  uint_large              first_name_length;
  Day07Location           first;
  Day07Location           second;
  Day07ResolvePath        path;
  const Day07ResolvePath *ancestor;
  boolean                 absolute;

  if (name_length == 0)
    return FALSE;

  /* Find only the requested location's definition. */

  line = input;

  while (line < end) {
    line_end = day07_character_find(line, end, '\n');

    if (line_end == NULL)
      line_end = end;

    if ((uint_large)(line_end - line) >= (name_length + 4) && day07_text_equals(line, name, name_length) &&
        day07_text_equals(line + name_length, " is ", 4))
      break;

    line = line_end < end ? line_end + 1 : end;
  }

  if (line == end)
    return FALSE;

  if (line_end > line && line_end[-1] == '\r')
    line_end--;

  /* Detect cycles within the reachable dependency chain. */

  for (ancestor = parent; ancestor != NULL; ancestor = ancestor->parent) {
    if (ancestor->line == line)
      return FALSE;
  }

  path.line   = line;
  path.parent = parent;

  cursor = line + name_length + 4;

  /* LOCATION is between FIRST and SECOND */

  if (day07_text_consume(&cursor, line_end, "between ")) {
    first_name = cursor;
    separator  = day07_character_find(cursor, line_end, ' ');

    if (separator == NULL)
      return FALSE;

    first_name_length = (uint_large)(separator - first_name);
    cursor            = separator;

    if (!day07_text_consume(&cursor, line_end, " and "))
      return FALSE;

    if (!day07_location_resolve(input, end, first_name, first_name_length, &path, &first))
      return FALSE;

    if (!day07_location_resolve(input, end, cursor, (uint_large)(line_end - cursor), &path, &second))
      return FALSE;

    result->x = (first.x + second.x) * 0.5;
    result->y = (first.y + second.y) * 0.5;

    return TRUE;
  }

  /* LOCATION is at X,Y
     LOCATION is X,Y from OTHER */

  absolute = day07_text_consume(&cursor, line_end, "at ");

  if (!day07_number_read(&cursor, line_end, &first.x))
    return FALSE;

  if (!day07_text_consume(&cursor, line_end, ","))
    return FALSE;

  if (!day07_number_read(&cursor, line_end, &first.y))
    return FALSE;

  if (absolute) {
    if (cursor != line_end)
      return FALSE;

    *result = first;

    return TRUE;
  }

  /* Resolve relative coordinates. */

  if (!day07_text_consume(&cursor, line_end, " from "))
    return FALSE;

  if (!day07_location_resolve(input, end, cursor, (uint_large)(line_end - cursor), &path, &second))
    return FALSE;

  result->x = second.x + first.x;
  result->y = second.y + first.y;

  return TRUE;
}

NexusError *aoc_y2026_day07_solve(const char *input, uint_large length, boolean example) {
  AocRuntime    runtime;
  Day07Location part1;
  boolean       resolved;

  runtime = aoc_runtime_create();

  (void)example;

  aoc_runtime_timing_start(&runtime, "Part 1");

  resolved = day07_location_resolve(input, input + length, "SHOVEL", 6, NULL, &part1);

  aoc_runtime_timing_stop(&runtime);

  if (!resolved) {
    aoc_runtime_destroy(&runtime);

    NEXUS_PROGRAM_PANIC("Unable to resolve SHOVEL coordinates");
  }

  aoc_runtime_result_report(&runtime, 1, "%.17g,%.17g", part1.x, part1.y);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}