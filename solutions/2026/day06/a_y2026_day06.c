#include <nexus.h>
#include <blaze.h>

#include "aoc.h"

typedef struct AocLight {
  uint64     id;
  uint_large neighbours[4];
  uint_large neighbour_count;
  uint_large distances[2];
} AocLight;

extern AocSolverFn aoc_y2026_day06_solve;

/* Map arbitrary light IDs to stable indices in the contiguous light list. */
static uint_large aoc_day06_light_index_get(NexusDataList *lights, NexusDataHashMap *indices, uint64 id) {
  AocLight    light;
  uint_large *index;
  boolean     inserted;

  index = (uint_large *)nexus_data_hashmap_insert(indices, &id, &inserted);

  if (inserted) {
    nexus_memory_bytes_clear(&light, NEXUS_SIZEOF(light));

    light.id = id;
    *index   = nexus_data_list_length_get(lights);

    nexus_data_list_append(lights, &light);
  }

  return *index;
}

/*
 * Breadth-first search computes shortest distances in an unweighted graph.
 * Mark each light when enqueuing it so that it is visited exactly once.
 * Starting from a grid corner, the maximum distance is the graph diameter.
 */
static uint_large aoc_day06_distances_compute(AocLight *lights, uint_large light_count, uint_large start, uint_large pass) {
  NexusDataQueue *queue;
  uint_large      current;
  uint_large      neighbour;
  uint_large      maximum_distance;
  uint_large      i;

  queue            = nexus_data_queue_create(NEXUS_SIZEOF(uint_large), light_count);
  maximum_distance = 0;

  for (i = 0; i < light_count; i++)
    lights[i].distances[pass] = UINT_LARGE_MAX_VAL;

  lights[start].distances[pass] = 0;
  nexus_data_queue_push(queue, &start);

  while (nexus_data_queue_pop(queue, &current)) {
    for (i = 0; i < lights[current].neighbour_count; i++) {
      neighbour = lights[current].neighbours[i];

      if (lights[neighbour].distances[pass] != UINT_LARGE_MAX_VAL)
        continue;

      lights[neighbour].distances[pass] = lights[current].distances[pass] + 1;

      if (lights[neighbour].distances[pass] > maximum_distance)
        maximum_distance = lights[neighbour].distances[pass];

      nexus_data_queue_push(queue, &neighbour);
    }
  }

  nexus_data_queue_destroy(queue);

  return maximum_distance;
}

NexusError *aoc_y2026_day06_solve(const char *input, uint_large length, boolean example) {
  AocRuntime             runtime;
  NexusError            *error;
  NexusDataList         *light_list;
  NexusDataHashMap      *indices;
  NexusDataHashMapConfig map_config;
  AocLight              *lights;
  AocLight              *source;
  AocLight              *target;
  uint64                 part1;
  BVector2i64            part2;
  uint64                 id;
  uint_large             position;
  uint_large             source_index;
  uint_large             target_index;
  uint_large             light_count;
  uint_large             first_corner;
  uint_large             second_corner;
  uint_large             diameter;
  uint_large             centre_distance;
  uint_large             centre_count;
  uint_large             i;
  boolean                reading_source;
  uint64                 light_ids[4];
  uint_large             light_index;
  BVector2i64            local_positions[4];
  BVector2i64            world_positions[3];
  BVector2i64            transformed[4];
  BVector2i64            relative_position;
  BVector2i64            signs;
  int64                  axis_length;
  int64                  distance_a;
  int64                  distance_b;
  int64                  x;
  int64                  y;
  uint_large             orientation;
  uint_large             orientation_count;

  runtime        = aoc_runtime_create();
  part1          = 0;
  part2          = blaze_vector2i64_make(0, 0);
  position       = 0;
  reading_source = TRUE;
  source_index   = UINT_LARGE_MAX_VAL;

  aoc_runtime_timing_start(&runtime, "Input Parsing");

  light_list = nexus_data_list_create(NEXUS_SIZEOF(AocLight), 256);

  nexus_data_hashmap_config_initialize(&map_config, NEXUS_SIZEOF(uint64), NEXUS_SIZEOF(uint_large));

  map_config.seed        = 0;
  map_config.seed_is_set = TRUE;

  error = nexus_data_hashmap_create(&map_config, &indices);

  if (error->code != GLOBAL_NEXUS_ERROR_SUCCESS) {
    nexus_data_list_destroy(light_list);
    aoc_runtime_timing_stop(&runtime);
    aoc_runtime_destroy(&runtime);

    return error;
  }

  /* Parse the borrowed, length-bounded input into an undirected adjacency list. */
  while (position < length) {
    if (input[position] == '\r' || input[position] == '\n') {
      reading_source = TRUE;
      position++;
      continue;
    }

    if (input[position] == '-' || input[position] == ',') {
      position++;
      continue;
    }

    NEXUS_PROGRAM_ASSERT_ALWAYS(input[position] >= '0' && input[position] <= '9', "Expected a light ID");

    id = 0;

    while (position < length && input[position] >= '0' && input[position] <= '9') {
      NEXUS_PROGRAM_ASSERT_ALWAYS(id <= (UINT64_MAX_VAL - (uint64)(input[position] - '0')) / 10, "Light ID overflow");

      id = (id * 10) + (uint64)(input[position] - '0');
      position++;
    }

    target_index = aoc_day06_light_index_get(light_list, indices, id);

    if (reading_source) {
      source_index   = target_index;
      reading_source = FALSE;
      continue;
    }

    /* Resolve pointers only after insertion, which may have relocated the list. */
    source = (AocLight *)nexus_data_list_at(light_list, source_index);
    target = (AocLight *)nexus_data_list_at(light_list, target_index);

    NEXUS_PROGRAM_ASSERT_ALWAYS(source_index != target_index, "Self-connection");

    /* Ignore duplicate undirected connections. */
    for (i = 0; i < source->neighbour_count; i++) {
      if (source->neighbours[i] == target_index)
        break;
    }

    if (i < source->neighbour_count)
      continue;

    NEXUS_PROGRAM_ASSERT_ALWAYS(source->neighbour_count < 4, "Too many neighbours");
    NEXUS_PROGRAM_ASSERT_ALWAYS(target->neighbour_count < 4, "Too many neighbours");

    source->neighbours[source->neighbour_count++] = target_index;
    target->neighbours[target->neighbour_count++] = source_index;
  }

  light_count = nexus_data_list_length_get(light_list);
  lights      = (AocLight *)nexus_data_list_data_get(light_list);

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1");

  /* In a complete rectangular grid, only the four corners have degree two. */
  first_corner = UINT_LARGE_MAX_VAL;

  for (i = 0; i < light_count; i++) {
    if (lights[i].neighbour_count == 2) {
      first_corner = i;
      break;
    }
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(first_corner != UINT_LARGE_MAX_VAL, "No corner found");

  diameter = aoc_day06_distances_compute(lights, light_count, first_corner, 0);

  /*
   * The diagonally opposite corner is at distance diameter. Either of the
   * remaining corners is suitable as the second BFS origin.
   */
  second_corner = UINT_LARGE_MAX_VAL;

  for (i = 0; i < light_count; i++) {
    NEXUS_PROGRAM_ASSERT_ALWAYS(lights[i].distances[0] != UINT_LARGE_MAX_VAL, "Disconnected grid");

    if (second_corner == UINT_LARGE_MAX_VAL && lights[i].neighbour_count == 2 && lights[i].distances[0] > 0 && lights[i].distances[0] < diameter)
      second_corner = i;
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(second_corner != UINT_LARGE_MAX_VAL, "No adjacent corner found");
  NEXUS_PROGRAM_ASSERT_ALWAYS(diameter % 2 == 0, "Invalid grid diameter");

  aoc_day06_distances_compute(lights, light_count, second_corner, 1);

  /*
   * Every corner is half the diameter away from the centre. The intersection
   * of the two distance contours from adjacent corners identifies it uniquely.
   */
  centre_distance = diameter / 2;
  centre_count    = 0;

  for (i = 0; i < light_count; i++) {
    if (lights[i].distances[0] == centre_distance && lights[i].distances[1] == centre_distance) {
      part1 = lights[i].id;
      centre_count++;
    }
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(centre_count == 1, "Expected exactly one centre light");

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 2");

  light_ids[0] = 1;
  light_ids[1] = 2;
  light_ids[2] = 3;

  if (example) {
    light_ids[3]       = 7;
    world_positions[0] = blaze_vector2i64_make(11, 20);
    world_positions[1] = blaze_vector2i64_make(10, 22);
    world_positions[2] = blaze_vector2i64_make(12, 20);
  } else {
    light_ids[3]       = 2026;
    world_positions[0] = blaze_vector2i64_make(47, 30);
    world_positions[1] = blaze_vector2i64_make(29, 59);
    world_positions[2] = blaze_vector2i64_make(56, 35);
  }

  /*
   * Establish a local coordinate system: first corner (0, 0), second
   * corner (L, 0), where L is the distance between the two corners.
   *
   * The BFS distances are Manhattan distances:
   *   d0 = x + y
   *   d1 = L - x + y
   *
   * Solving these equations gives:
   *   x = (d0 - d1 + L) / 2
   *   y = d0 - x
   *
   * Only the three anchor lights and the target need actual coordinates.
   * Use signed arithmetic because d0 - d1 can be negative.
   */
  NEXUS_PROGRAM_ASSERT_ALWAYS(diameter <= (uint64)(INT64_MAX_VAL / 4), "Grid exceeds signed coordinate range");

  axis_length = (int64)lights[second_corner].distances[0];

  for (i = 0; i < 4; i++) {
    NEXUS_PROGRAM_ASSERT_ALWAYS(nexus_data_hashmap_get_copy(indices, &light_ids[i], &light_index), "Required light ID not found");

    distance_a = (int64)lights[light_index].distances[0];
    distance_b = (int64)lights[light_index].distances[1];

    NEXUS_PROGRAM_ASSERT_ALWAYS((distance_a - distance_b + axis_length) % 2 == 0, "Non-integral grid coordinate");

    x = (distance_a - distance_b + axis_length) / 2;
    y = distance_a - x;

    NEXUS_PROGRAM_ASSERT_ALWAYS(x >= 0 && x <= axis_length && y >= 0 && y <= (int64)diameter - axis_length, "Coordinate outside grid");

    local_positions[i] = blaze_vector2i64_make(x, y);
  }

  /*
   * There are eight possible axis-aligned orientations: two axis orders
   * (x/y or y/x) and four independent sign combinations.
   *
   * Express every light relative to anchor 1, apply the orientation, and
   * translate it to the prescribed world position of anchor 1. The other
   * two anchors determine which orientation is correct.
   */
  orientation_count = 0;

  for (orientation = 0; orientation < 8; orientation++) {
    signs = blaze_vector2i64_make((orientation & 1) ? -1 : 1, (orientation & 2) ? -1 : 1);

    for (i = 0; i < 4; i++) {
      relative_position = blaze_vector2i64_subtract(local_positions[i], local_positions[0]);

      if (orientation & 4)
        relative_position = blaze_vector2i64_make(relative_position.y, relative_position.x);

      relative_position = blaze_vector2i64_multiply(relative_position, signs);
      transformed[i]    = blaze_vector2i64_add(world_positions[0], relative_position);
    }

    if (transformed[1].x != world_positions[1].x || transformed[1].y != world_positions[1].y || transformed[2].x != world_positions[2].x ||
        transformed[2].y != world_positions[2].y)
      continue;

    part2 = transformed[3];
    orientation_count++;
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(orientation_count == 1, "Expected exactly one grid orientation");

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_result_report(&runtime, 1, "%llu", (unsigned long long)part1);
  aoc_runtime_result_report(&runtime, 2, "%lld,%lld", (long long)part2.x, (long long)part2.y);

  nexus_data_hashmap_destroy(indices);
  nexus_data_list_destroy(light_list);
  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}
