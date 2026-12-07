#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day07_solve;

/*
Summary: a borrowed, non-null-terminated location identifier.
Ownership: references the original input buffer.
*/
typedef struct Day07Name {
  const char *text;
  uint_large  length;
} Day07Name;

/*
Summary: resolved two-dimensional coordinates.
Description: floating-point components preserve fractional midpoints
  throughout recursive resolution.
*/
typedef struct Day07Location {
  real64 x;
  real64 y;
} Day07Location;

/*
Summary: a stack-local entry in the active resolution path.
Description: tracks identifiers rather than instructions because an
  instruction can be traversed in either direction.
Ownership: each entry borrows its parent from the preceding stack frame.
*/
typedef struct Day07ResolvePath {
  Day07Name                      name;
  const struct Day07ResolvePath *parent;
} Day07ResolvePath;

/* Compare bounded text without requiring null termination. */
static boolean day07_text_equals(const char *left, const char *right, uint_large length) {
  uint_large i;

  for (i = 0; i < length; i++) {
    if (left[i] != right[i])
      return FALSE;
  }

  return TRUE;
}

static boolean day07_name_equals(Day07Name left, Day07Name right) {
  return left.length == right.length && day07_text_equals(left.text, right.text, left.length);
}

/* Search within the half-open interval [cursor, end). */
static const char *day07_character_find(const char *cursor, const char *end, char character) {
  while (cursor < end) {
    if (*cursor == character)
      return cursor;

    cursor++;
  }

  return NULL;
}

/*
Summary: consumes a null-terminated literal from bounded input.
Returns: FALSE on mismatch, leaving the cursor unchanged.
*/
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

/*
Summary: reads a contiguous sequence of capital letters.
Returns: a borrowed identifier; an empty identifier indicates that
  no name was present.
*/
static Day07Name day07_name_read(const char **cursor, const char *end) {
  Day07Name name;

  name.text = *cursor;

  while (*cursor < end && **cursor >= 'A' && **cursor <= 'Z')
    (*cursor)++;

  name.length = (uint_large)(*cursor - name.text);

  return name;
}

/*
Summary: determines whether bounded text references a location.
Description: compares complete identifiers to prevent X from matching
  a substring of another identifier, such as AX or XYZ.
*/
static boolean day07_name_referenced(const char *cursor, const char *end, Day07Name name) {
  Day07Name candidate;

  while (cursor < end) {
    if (*cursor < 'A' || *cursor > 'Z') {
      cursor++;
      continue;
    }

    candidate = day07_name_read(&cursor, end);

    if (day07_name_equals(candidate, name))
      return TRUE;
  }

  return FALSE;
}

/*
Summary: reads an optionally signed decimal integer.
Description: stores the number as real64 for subsequent coordinate arithmetic.
Returns: FALSE if no number is present; cursor and result remain unchanged.
*/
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

/*
Summary: lazily resolves a location through bidirectional dependency traversal.
Description:
  Forward resolution is prioritized because an instruction defining the
  requested location normally provides the shortest resolution path.

  When forward resolution fails, instructions referencing the requested
  location are considered and their coordinate operations inverted.

  Supported constraints:
    A is at X,Y            A = (X,Y)
    A is X,Y from B        A = B + (X,Y); B = A - (X,Y)
    A is between B and C   A = (B + C) / 2;
                           B = 2A - C; C = 2A - B

  Only instructions involving the requested location are fully interpreted.
  Failed branches are abandoned without affecting alternative branches.

Params:
  input   beginning of the borrowed instruction buffer
  end     exclusive end of the instruction buffer
  name    identifier of the location to resolve
  parent  preceding resolution path; NULL for an independent request
  result  out; written only on successful resolution

Returns: TRUE when the location can be derived from independently
  resolvable dependencies.

Errors: returns FALSE when no usable resolution path exists.
  Missing definitions, malformed instructions and circular dependencies
  invalidate individual resolution branches.

Ownership: no allocations; input and identifiers are borrowed.
*/
static boolean day07_location_resolve(const char *input, const char *end, Day07Name name, const Day07ResolvePath *parent, Day07Location *result) {
  const char             *line;
  const char             *line_end;
  const char             *next_line;
  const char             *cursor;
  const Day07ResolvePath *ancestor;
  Day07ResolvePath        path;
  Day07Name               defined_name;
  Day07Name               first_name;
  Day07Name               second_name;
  Day07Location           first;
  Day07Location           second;
  Day07Location           offset;
  uint32                  pass;
  boolean                 direct;
  boolean                 absolute;

  if (name.length == 0)
    return FALSE;

  /*
    A location already being resolved cannot provide an independent
    coordinate value to the current branch.
  */
  for (ancestor = parent; ancestor != NULL; ancestor = ancestor->parent) {
    if (day07_name_equals(ancestor->name, name))
      return FALSE;
  }

  path.name   = name;
  path.parent = parent;

  /*
    Pass 0: resolve instructions defining the requested location.
    Pass 1: resolve instructions referencing the requested location.
  */
  for (pass = 0; pass < 2; pass++) {
    for (line = input; line < end; line = next_line) {
      line_end = day07_character_find(line, end, '\n');

      if (line_end == NULL)
        line_end = end;

      next_line = line_end < end ? line_end + 1 : end;

      if (line_end > line && line_end[-1] == '\r')
        line_end--;

      cursor       = line;
      defined_name = day07_name_read(&cursor, line_end);

      if (defined_name.length == 0)
        continue;

      direct = day07_name_equals(defined_name, name);

      if (direct != (pass == 0))
        continue;

      if (!day07_text_consume(&cursor, line_end, " is "))
        continue;

      /*
        Reject unrelated instructions before interpreting their
        coordinate values or dependencies.
      */
      if (!direct && !day07_name_referenced(cursor, line_end, name))
        continue;

      /* A is between B and C */

      if (day07_text_consume(&cursor, line_end, "between ")) {
        first_name = day07_name_read(&cursor, line_end);

        if (!day07_text_consume(&cursor, line_end, " and "))
          continue;

        second_name = day07_name_read(&cursor, line_end);

        if (cursor != line_end || first_name.length == 0 || second_name.length == 0)
          continue;

        if (direct) {
          /* A = (B + C) / 2 */

          if (!day07_location_resolve(input, end, first_name, &path, &first))
            continue;

          if (!day07_location_resolve(input, end, second_name, &path, &second))
            continue;

          result->x = (first.x + second.x) * 0.5;
          result->y = (first.y + second.y) * 0.5;

          return TRUE;
        }

        /*
          Reverse midpoint resolution requires the midpoint itself
          and the independently resolvable opposite endpoint.
        */
        if (!day07_location_resolve(input, end, defined_name, &path, &first))
          continue;

        if (day07_name_equals(first_name, name) && day07_name_equals(second_name, name)) {
          /* A = (B + B) / 2 implies B = A. */

          *result = first;

          return TRUE;
        }

        if (day07_name_equals(first_name, name)) {
          /* B = 2A - C */

          if (!day07_location_resolve(input, end, second_name, &path, &second))
            continue;
        } else if (day07_name_equals(second_name, name)) {
          /* C = 2A - B */

          if (!day07_location_resolve(input, end, first_name, &path, &second))
            continue;
        } else {
          continue;
        }

        result->x = (2.0 * first.x) - second.x;
        result->y = (2.0 * first.y) - second.y;

        return TRUE;
      }

      /* A is at X,Y
         A is X,Y from B */

      absolute = day07_text_consume(&cursor, line_end, "at ");

      if (!day07_number_read(&cursor, line_end, &offset.x))
        continue;

      if (!day07_text_consume(&cursor, line_end, ","))
        continue;

      if (!day07_number_read(&cursor, line_end, &offset.y))
        continue;

      if (absolute) {
        if (!direct || cursor != line_end)
          continue;

        *result = offset;

        return TRUE;
      }

      if (!day07_text_consume(&cursor, line_end, " from "))
        continue;

      first_name = day07_name_read(&cursor, line_end);

      if (cursor != line_end || first_name.length == 0)
        continue;

      if (direct) {
        /* A = B + offset */

        if (!day07_location_resolve(input, end, first_name, &path, &first))
          continue;

        result->x = first.x + offset.x;
        result->y = first.y + offset.y;

        return TRUE;
      }

      /* B = A - offset */

      if (!day07_name_equals(first_name, name))
        continue;

      if (!day07_location_resolve(input, end, defined_name, &path, &first))
        continue;

      result->x = first.x - offset.x;
      result->y = first.y - offset.y;

      return TRUE;
    }
  }

  return FALSE;
}

/*
Summary: a linear coordinate constraint involving up to three locations.
Description:
  The number of locations determines the equation coefficients:

    1: A = offset
    2: A - B = offset
    3: 2A - B - C = 0

  Both coordinate dimensions share the same coefficients and differ
  only in their right-hand-side values.
*/
typedef struct Day07Equation {
  uint_large    locations[3];
  uint32        count;
  Day07Location offset;
  boolean       active;
} Day07Equation;

/*
Summary: retrieves or registers a location identifier.
Description: identifiers borrow their storage from the original input.
  Each distinct identifier corresponds to one matrix column.
*/
static uint_large day07_name_index_get(Day07Name *names, uint_large *count, Day07Name name) {
  uint_large i;

  for (i = 0; i < *count; i++) {
    if (day07_name_equals(names[i], name))
      return i;
  }

  i = *count;

  names[i] = name;
  (*count)++;

  return i;
}

/*
Summary: resolves a location through Gaussian elimination.
Description:
  Recursive resolution requires independently resolvable dependencies.
  This requirement does not hold for mutually dependent constraints.

  Instead, each instruction is represented as a linear equation.
  Duplicate location definitions contribute additional equations
  rather than replacing previous definitions.

  Only equations belonging to the target's connected component
  participate in elimination.

  The target occupies column zero, which is deliberately excluded
  from pivot selection. Eliminating the remaining variables first
  allows the target to be isolated even when the complete system
  is underdetermined.

  The X and Y coordinates are solved simultaneously because both
  dimensions share the same coefficient matrix.

Params:
  input   beginning of the borrowed instruction buffer
  end     exclusive end of the instruction buffer
  target  identifier of the location to resolve
  result  out; written only on successful resolution

Returns: TRUE if the target is uniquely determined.
Errors: FALSE on malformed input or failure to isolate the target.
Ownership: all temporary allocations are released before returning.
*/
static boolean day07_location_resolve_linear(const char *input, const char *end, Day07Name target, Day07Location *result) {
  Day07Name     *names;
  Day07Equation *equations;
  Day07Equation *equation;
  uint_large    *columns;
  real64        *matrix;

  Day07Name parsed_names[3];

  const char *line;
  const char *line_end;
  const char *next_line;
  const char *cursor;

  real64 *pivot_row;
  real64 *current_row;
  real64  pivot_magnitude;
  real64  magnitude;
  real64  factor;
  real64  temporary;

  uint_large line_count;
  uint_large name_count;
  uint_large equation_count;
  uint_large column_count;
  uint_large row_count;
  uint_large width;
  uint_large rank;
  uint_large pivot;
  uint_large row;
  uint_large column;
  uint_large i;
  uint_large j;

  boolean absolute;
  boolean changed;
  boolean resolved;

  const real64 tolerance = 1e-10;

  /*
    Each instruction introduces at most three identifiers.
    Reserve sufficient storage without copying identifier strings.
  */
  line_count = 1;

  for (cursor = input; cursor < end; cursor++) {
    if (*cursor == '\n')
      line_count++;
  }

  names     = (Day07Name *)nexus_memory_allocate(((line_count * 3) + 1) * sizeof(Day07Name));
  equations = (Day07Equation *)nexus_memory_allocate(line_count * sizeof(Day07Equation));
  columns   = NULL;
  matrix    = NULL;

  resolved       = FALSE;
  name_count     = 1;
  equation_count = 0;

  names[0] = target;

  /*
    Parse instructions into sparse equations. Every instruction is
    retained, including multiple definitions of the same location.
  */
  for (line = input; line < end; line = next_line) {
    line_end = day07_character_find(line, end, '\n');

    if (line_end == NULL)
      line_end = end;

    next_line = line_end < end ? line_end + 1 : end;

    if (line_end > line && line_end[-1] == '\r')
      line_end--;

    if (line == line_end)
      continue;

    equation = &equations[equation_count];
    cursor   = line;

    equation->active   = FALSE;
    equation->offset.x = 0.0;
    equation->offset.y = 0.0;

    parsed_names[0] = day07_name_read(&cursor, line_end);

    if (parsed_names[0].length == 0 || !day07_text_consume(&cursor, line_end, " is "))
      goto cleanup;

    if (day07_text_consume(&cursor, line_end, "between ")) {
      /* 2A - B - C = 0 */

      equation->count = 3;
      parsed_names[1] = day07_name_read(&cursor, line_end);

      if (!day07_text_consume(&cursor, line_end, " and "))
        goto cleanup;

      parsed_names[2] = day07_name_read(&cursor, line_end);
    } else {
      absolute = day07_text_consume(&cursor, line_end, "at ");

      if (!day07_number_read(&cursor, line_end, &equation->offset.x))
        goto cleanup;

      if (!day07_text_consume(&cursor, line_end, ","))
        goto cleanup;

      if (!day07_number_read(&cursor, line_end, &equation->offset.y))
        goto cleanup;

      if (absolute) {
        /* A = offset */

        equation->count = 1;
      } else {
        /* A - B = offset */

        equation->count = 2;

        if (!day07_text_consume(&cursor, line_end, " from "))
          goto cleanup;

        parsed_names[1] = day07_name_read(&cursor, line_end);
      }
    }

    if (cursor != line_end)
      goto cleanup;

    for (i = 0; i < equation->count; i++) {
      if (parsed_names[i].length == 0)
        goto cleanup;

      equation->locations[i] = day07_name_index_get(names, &name_count, parsed_names[i]);
    }

    equation_count++;
  }

  /*
    Discover the target's connected component.

    UINT_LARGE_MAX_VAL identifies locations that have not yet been
    reached. Repeatedly activate equations touching a reached location
    until no additional locations or equations can be discovered.
  */
  columns = (uint_large *)nexus_memory_allocate(name_count * sizeof(uint_large));

  for (i = 0; i < name_count; i++)
    columns[i] = UINT_LARGE_MAX_VAL;

  columns[0] = 0;
  row_count  = 0;

  do {
    changed = FALSE;

    for (i = 0; i < equation_count; i++) {
      equation = &equations[i];

      if (equation->active)
        continue;

      for (j = 0; j < equation->count; j++) {
        if (columns[equation->locations[j]] != UINT_LARGE_MAX_VAL)
          break;
      }

      if (j == equation->count)
        continue;

      equation->active = TRUE;

      for (j = 0; j < equation->count; j++)
        columns[equation->locations[j]] = 0;

      row_count++;
      changed = TRUE;
    }
  } while (changed);

  if (row_count == 0)
    goto cleanup;

  /*
    Compact the connected component into contiguous matrix columns.
    Unrelated locations receive no matrix storage.
  */
  column_count = 0;

  for (i = 0; i < name_count; i++) {
    if (columns[i] != UINT_LARGE_MAX_VAL) {
      columns[i] = column_count;
      column_count++;
    }
  }

  /*
    The final two columns contain the right-hand sides of the
    horizontal and vertical coordinate equations.
  */
  width  = column_count + 2;
  matrix = (real64 *)nexus_memory_allocate(row_count * width * sizeof(real64));

  nexus_memory_bytes_clear(matrix, row_count * width * sizeof(real64));

  row = 0;

  for (i = 0; i < equation_count; i++) {
    equation = &equations[i];

    if (!equation->active)
      continue;

    current_row = matrix + (row * width);

    current_row[columns[equation->locations[0]]] += equation->count == 3 ? 2.0 : 1.0;

    for (j = 1; j < equation->count; j++)
      current_row[columns[equation->locations[j]]] -= 1.0;

    current_row[column_count]     = equation->offset.x;
    current_row[column_count + 1] = equation->offset.y;

    row++;
  }

  /*
    Gaussian elimination with partial pivoting.

    Column zero is intentionally preserved. Every other variable is
    eliminated from the remaining rows wherever a usable pivot exists.

    A missing pivot indicates a free variable, not necessarily an
    unsolvable target.
  */
  rank = 0;

  for (column = 1; column < column_count && rank < row_count; column++) {
    pivot           = rank;
    pivot_magnitude = 0.0;

    for (row = rank; row < row_count; row++) {
      current_row = matrix + (row * width);
      magnitude   = current_row[column];

      if (magnitude < 0.0)
        magnitude = -magnitude;

      if (magnitude > pivot_magnitude) {
        pivot           = row;
        pivot_magnitude = magnitude;
      }
    }

    if (pivot_magnitude <= tolerance)
      continue;

    pivot_row   = matrix + (rank * width);
    current_row = matrix + (pivot * width);

    /* Move the numerically strongest pivot into the current row. */

    if (pivot != rank) {
      for (j = 0; j < width; j++) {
        temporary      = pivot_row[j];
        pivot_row[j]   = current_row[j];
        current_row[j] = temporary;
      }
    }

    /*
      Subtract a multiple of the pivot equation from every
      subsequent equation, removing the selected variable.
    */
    for (row = rank + 1; row < row_count; row++) {
      current_row = matrix + (row * width);

      if (current_row[column] == 0.0)
        continue;

      factor = current_row[column] / pivot_row[column];

      for (j = 0; j < width; j++)
        current_row[j] -= (factor * pivot_row[j]);

      current_row[column] = 0.0;
    }

    rank++;
  }

  /*
    Search the remaining equations for one involving only the target:

      coefficient * target = offset

    Such an equation uniquely determines the requested location,
    independently of any free variables elsewhere in the system.
  */
  for (row = rank; row < row_count; row++) {
    current_row = matrix + (row * width);

    if (current_row[0] >= -tolerance && current_row[0] <= tolerance)
      continue;

    for (column = 1; column < column_count; column++) {
      if (current_row[column] < -tolerance || current_row[column] > tolerance)
        break;
    }

    if (column != column_count)
      continue;

    result->x = current_row[column_count] / current_row[0];
    result->y = current_row[column_count + 1] / current_row[0];

    resolved = TRUE;

    break;
  }

cleanup:

  if (matrix != NULL)
    nexus_memory_deallocate(matrix);

  if (columns != NULL)
    nexus_memory_deallocate(columns);

  nexus_memory_deallocate(equations);
  nexus_memory_deallocate(names);

  return resolved;
}

/*
Summary: resolves the shovel and quantum uncertainty barrel coordinates.
Description: both parts use the same bidirectional resolution algorithm.
  Example input is permitted to omit the barrel location.
*/
NexusError *aoc_y2026_day07_solve(const char *input, uint_large length, boolean example) {
  AocRuntime    runtime;
  Day07Name     target;
  Day07Location part1;
  Day07Location part2;
  boolean       part1_resolved;
  boolean       part2_resolved;

  runtime = aoc_runtime_create();

  aoc_runtime_timing_start(&runtime, "Part 1");

  target.text   = "SHOVEL";
  target.length = 6;

  part1_resolved = day07_location_resolve(input, input + length, target, NULL, &part1);

  aoc_runtime_timing_stop(&runtime);

  if (!part1_resolved) {
    aoc_runtime_destroy(&runtime);

    NEXUS_PROGRAM_PANIC("Unable to resolve SHOVEL coordinates");
  }

  aoc_runtime_timing_start(&runtime, "Part 2");

  target.text   = "X";
  target.length = 1;

  part2_resolved = day07_location_resolve_linear(input, input + length, target, &part2);

  aoc_runtime_timing_stop(&runtime);

  if (!part2_resolved && !example) {
    aoc_runtime_destroy(&runtime);

    NEXUS_PROGRAM_PANIC("Unable to resolve X coordinates");
  }

  aoc_runtime_result_report(&runtime, 1, "%.17g,%.17g", part1.x, part1.y);

  if (part2_resolved)
    aoc_runtime_result_report(&runtime, 2, "%.17g,%.17g", part2.x, part2.y);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}