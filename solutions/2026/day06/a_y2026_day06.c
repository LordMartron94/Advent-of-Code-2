#include <nexus.h>

#include "aoc.h"

typedef struct AocLight {
  uint64     id;
  uint_large neighbours[4];
  uint_large neighbour_count;
  uint_large distances[2];
} AocLight;

extern AocSolverFn aoc_y2026_day06_solve;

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

  (void)example;

  runtime        = aoc_runtime_create();
  part1          = 0;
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

  nexus_data_hashmap_destroy(indices);

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1");

  /* Find an arbitrary corner. */
  first_corner = UINT_LARGE_MAX_VAL;

  for (i = 0; i < light_count; i++) {
    if (lights[i].neighbour_count == 2) {
      first_corner = i;
      break;
    }
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(first_corner != UINT_LARGE_MAX_VAL, "No corner found");

  diameter = aoc_day06_distances_compute(lights, light_count, first_corner, 0);

  /* Find another corner that is not diagonally opposite. */
  second_corner = UINT_LARGE_MAX_VAL;

  for (i = 0; i < light_count; i++) {
    if (lights[i].neighbour_count == 2 && lights[i].distances[0] > 0 && lights[i].distances[0] < diameter) {
      second_corner = i;
      break;
    }
  }

  NEXUS_PROGRAM_ASSERT_ALWAYS(second_corner != UINT_LARGE_MAX_VAL, "No adjacent corner found");
  NEXUS_PROGRAM_ASSERT_ALWAYS(diameter % 2 == 0, "Invalid grid diameter");

  aoc_day06_distances_compute(lights, light_count, second_corner, 1);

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

  aoc_runtime_result_report(&runtime, 1, "%llu", (unsigned long long)part1);

  nexus_data_list_destroy(light_list);
  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_UNIMPLEMENTED, "%s", "2026 day 06 part 2 is not implemented yet");
}