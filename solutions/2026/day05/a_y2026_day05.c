#include <nexus.h>

#include "aoc.h"

extern AocSolverFn aoc_y2026_day05_solve;

typedef enum AocInstructionKind {
  AIK_APPEND,
  AIK_MULTIPLY,
  AIK_DIVIDE,
  AIK_REPLACE,
  AIK_OCTAL,
  AIK_BACKSPACE,

  AIK_COUNT
} AocInstructionKind;

typedef struct AocInstruction {
  AocInstructionKind kind;
  uint_large         start;
  uint_large         size;
} AocInstruction;

static uint64 aoc_y2026_day05_digits_append(uint64 value, const char *digits, uint_large size) {
  uint_large i;

  for (i = 0; i < size; i++) {
    uint64 digit;

    digit = (uint64)(digits[i] - '0');

    NEXUS_PROGRAM_ASSERT_ALWAYS(digit <= 9, "Invalid digit");
    NEXUS_PROGRAM_ASSERT_ALWAYS(value <= (UINT64_MAX_VAL - digit) / 10, "Display overflow");

    value = (value * 10) + digit;
  }

  return value;
}

static uint64 aoc_y2026_day05_operation_apply(const char *input, uint64 current_value, AocInstruction instruction) {
  const char *token;

  token = &input[instruction.start];

  switch (instruction.kind) {
  case AIK_APPEND:
    return aoc_y2026_day05_digits_append(current_value, token, instruction.size);

  case AIK_MULTIPLY: {
    uint64 operand;

    operand = aoc_y2026_day05_digits_append(0, token + 1, instruction.size - 1);

    NEXUS_PROGRAM_ASSERT_ALWAYS(operand == 0 || current_value <= UINT64_MAX_VAL / operand, "Multiplication overflow");

    return current_value * operand;
  }
  case AIK_DIVIDE: {
    uint64 operand;

    operand = aoc_y2026_day05_digits_append(0, token + 1, instruction.size - 1);

    NEXUS_PROGRAM_ASSERT_ALWAYS(operand != 0, "Division by zero");

    return current_value / operand;
  }
  case AIK_REPLACE: {
    char display[32];
    char source[32];

    const char *replacement;

    uint_large display_length;
    uint_large source_length;
    uint_large replacement_length;
    uint_large cursor;
    uint64     new_value;

    source_length = 0;

    while (source_length < instruction.size && token[source_length] != '-') {
      source_length++;
    }

    NEXUS_PROGRAM_ASSERT_ALWAYS(source_length > 0 && source_length + 2 < instruction.size, "Invalid replacement");
    NEXUS_PROGRAM_ASSERT_ALWAYS(token[source_length + 1] == '>', "Invalid replacement");

    (void)nexus_strings_string_format_with_truncation(display, sizeof(display), "%llu", (unsigned long long)current_value);

    display_length = nexus_strings_string_length_get(display);

    if (source_length > display_length) {
      return current_value;
    }

    nexus_memory_bytes_copy(token, source, source_length);
    source[source_length] = '\0';

    replacement        = token + source_length + 2;
    replacement_length = instruction.size - source_length - 2;
    cursor             = 0;
    new_value          = 0;

    while (cursor < display_length) {
      if (nexus_strings_string_starts_with(&display[cursor], source)) {
        new_value = aoc_y2026_day05_digits_append(new_value, replacement, replacement_length);
        cursor += source_length;
      } else {
        new_value = aoc_y2026_day05_digits_append(new_value, &display[cursor], 1);
        cursor++;
      }
    }

    return new_value;
  }
  case AIK_OCTAL: {
    char display[32];

    (void)nexus_strings_string_format_with_truncation(display, sizeof(display), "%llo", (unsigned long long)current_value);

    return aoc_y2026_day05_digits_append(0, display, nexus_strings_string_length_get(display));
  }
  case AIK_BACKSPACE:
    return current_value / 10;

  case AIK_COUNT:
  default:
    NEXUS_PROGRAM_ASSERT_ALWAYS(FALSE, "Invalid instruction kind");
    return current_value;
  }
}

NexusError *aoc_y2026_day05_solve(const char *input, uint_large length, boolean example) {
  AocRuntime runtime;
  uint64     part1;
  uint64     part2;

  NexusDataList *instructions;
  AocInstruction instruction;
  boolean        instruction_active;
  uint_large     input_cursor;

  runtime = aoc_runtime_create();
  part1   = 0;
  part2   = 0;

  (void)example;

  aoc_runtime_timing_start(&runtime, "Input Parsing");

  instructions       = nexus_data_list_create(NEXUS_SIZEOF(AocInstruction), 32);
  instruction_active = FALSE;
  input_cursor       = 0;

  for (;;) {
    char current;

    if (input_cursor >= length) {
      break;
    }

    current = input[input_cursor];
    input_cursor++;

    if (current == '[') {
      instruction.kind  = AIK_APPEND;
      instruction.start = input_cursor;
      instruction.size  = 0;

      instruction_active = TRUE;
    } else if (instruction_active) {
      if (current == ']') {
        nexus_data_list_append(instructions, &instruction);
        instruction_active = FALSE;
      } else {
        if (instruction.size == 0) {
          switch (current) {
          case '*':
            instruction.kind = AIK_MULTIPLY;
            break;
          case '/':
            instruction.kind = AIK_DIVIDE;
            break;
          case 'o':
            instruction.kind = AIK_OCTAL;
            break;
          case 'b':
            instruction.kind = AIK_BACKSPACE;
            break;
          default:
            instruction.kind = AIK_APPEND;
            break;
          }
        } else if (current == '-') {
          instruction.kind = AIK_REPLACE;
        }

        instruction.size++;
      }
    }
  }

  aoc_runtime_timing_stop(&runtime);

  aoc_runtime_timing_start(&runtime, "Part 1 & 2");

  {
    uint8 part;

    for (part = 1; part <= 2; part++) {
      NexusDataHashMapConfig map_config;
      NexusDataHashMap      *map;
      NexusDataList         *reachable;
      NexusError            *error;

      uint_large instruction_amount;
      uint_large frontier_start;
      uint_large frontier_end;
      uint_large depth;

      uint64  initial_value;
      uint64 *result;

      nexus_data_hashmap_config_initialize(&map_config, NEXUS_SIZEOF(uint64), NEXUS_SIZEOF(boolean));

      map_config.initial_capacity = 1024;

      error = nexus_data_hashmap_create(&map_config, &map);

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        nexus_data_list_destroy(instructions);
        aoc_runtime_timing_stop(&runtime);
        aoc_runtime_destroy(&runtime);

        return error;
      }

      reachable = nexus_data_list_create(NEXUS_SIZEOF(uint64), 1024);

      initial_value      = 0;
      instruction_amount = nexus_data_list_length_get(instructions);
      frontier_start     = 0;
      frontier_end       = 1;
      depth              = 0;

      result = (part == 1) ? &part1 : &part2;

      *(boolean *)nexus_data_hashmap_insert(map, &initial_value, NULL) = TRUE;

      nexus_data_list_append(reachable, &initial_value);

      for (;;) {
        uint_large i;

        if (frontier_start == frontier_end) {
          break;
        }

        if (part == 1 && depth >= 3) {
          break;
        }

        for (i = frontier_start; i < frontier_end; i++) {
          uint64     current_value;
          uint_large j;

          current_value = *(const uint64 *)nexus_data_list_at_const(reachable, i);

          for (j = 0; j < instruction_amount; j++) {
            const AocInstruction *current_instruction;
            uint64                new_value;
            boolean               inserted;
            boolean              *entry;

            current_instruction = (const AocInstruction *)nexus_data_list_at_const(instructions, j);

            new_value = aoc_y2026_day05_operation_apply(input, current_value, *current_instruction);

            if (part == 2 && new_value > 9999) {
              continue;
            }

            entry = (boolean *)nexus_data_hashmap_insert(map, &new_value, &inserted);

            if (inserted) {
              *entry = TRUE;

              NEXUS_PROGRAM_ASSERT_ALWAYS(*result <= UINT64_MAX_VAL - new_value, "Result overflow");

              *result += new_value;

              nexus_data_list_append(reachable, &new_value);
            }
          }
        }

        frontier_start = frontier_end;
        frontier_end   = nexus_data_list_length_get(reachable);

        depth++;
      }

      nexus_data_hashmap_destroy(map);
      nexus_data_list_destroy(reachable);
    }
  }

  aoc_runtime_timing_stop(&runtime);

  nexus_data_list_destroy(instructions);

  aoc_runtime_result_report(&runtime, 1, "%llu", (unsigned long long)part1);
  aoc_runtime_result_report(&runtime, 2, "%llu", (unsigned long long)part2);

  aoc_runtime_destroy(&runtime);

  return NEXUS_PROGRAM_ERROR_SUCCESS();
}