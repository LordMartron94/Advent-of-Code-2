#include <nexus.h>
#include <agora.h>

#include "aoc.h"
#ifndef AOC_REGISTRY_HEADER
#  define AOC_REGISTRY_HEADER "a_registry.h"
#endif
#include AOC_REGISTRY_HEADER

static NexusError *repl_execute(const AParsedCommand *command, void *user_data) {
  const char              *language   = NULL;
  const char              *input_name = NULL;
  const char              *action     = command->command;
  const char              *child_arguments[42];
  char                     option_names[AGORA_COMMAND_MAX_KWARG_COUNT][64];
  const char              *iteration_name = "0";
  const char              *sample_name    = "9";
  const char              *report_name    = NULL;
  const char              *number_arguments[4];
  const AocSolution       *solution = NULL;
  NexusProcessSpawnOptions options;
  NexusProcessExitStatus   status;
  NexusProcess            *process;
  NexusError              *error;
  NexusError              *close_error;
  NexusPath                input_path;
  NexusFileHandle         *file;
  char                     path_buffer[NEXUS_FILESYSTEM_MAX_PATH_LENGTH + 1];
  char                    *input;
  uint_large               length;
  uint_large               bytes_read;
  uint_large               index;
  uint32                   year = 0;
  uint32                   day  = 0;
  uint32                   values[4];
  uint32                   iterations = 0;
  uint32                   samples    = 9;
  uint32                   sample;
  uint32                   iteration;
  uint32                   number_count;
  uint32                   child_count;
  boolean                  measuring;
  boolean                  worker;
  boolean                  profile_worker;
  NexusTime                started;
  NexusTime                finished;
  NexusDuration            elapsed;
  uint64                   durations[1000];
  char                     report_buffer[32768];
  uint_large               report_length;
  uint_large               report_written;
  boolean                  exited;
  boolean                  eof;
  boolean                  listing;
  boolean                  running;
  boolean                  example = FALSE;
  const char              *cursor;
  NexusStringFormatResult  formatted;

  (void)user_data;
  listing        = nexus_strings_string_equals(action, "list");
  measuring      = nexus_strings_string_equals(action, "bench") || nexus_strings_string_equals(action, "profile");
  profile_worker = nexus_strings_string_equals(action, "__profile");
  worker         = profile_worker || nexus_strings_string_equals(action, "__bench");
  running        = worker || nexus_strings_string_equals(action, "run");

  if ((listing && command->args_count != 0) || (!listing && command->args_count != 2)) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Use list, or run|fetch|new|bench|profile YEAR DAY");
  }

  for (index = 0; index < command->kwargs_count; ++index) {
    if ((running || measuring) && nexus_strings_string_equals(command->kwargs[index].key, "lang") && command->kwargs[index].value != NULL) {
      language = command->kwargs[index].value;
    } else if ((running || measuring) && nexus_strings_string_equals(command->kwargs[index].key, "input") && command->kwargs[index].value != NULL) {
      input_name = command->kwargs[index].value;
    } else if ((running || measuring) && nexus_strings_string_equals(command->kwargs[index].key, "example")) {
      if (command->kwargs[index].value != NULL) {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Example does not take an option value");
      }

      example = TRUE;
    } else if (worker && nexus_strings_string_equals(command->kwargs[index].key, "iterations") && command->kwargs[index].value != NULL) {
      iteration_name = command->kwargs[index].value;
    } else if (worker && nexus_strings_string_equals(command->kwargs[index].key, "samples") && command->kwargs[index].value != NULL) {
      sample_name = command->kwargs[index].value;
    } else if (worker && nexus_strings_string_equals(command->kwargs[index].key, "report") && command->kwargs[index].value != NULL) {
      report_name = command->kwargs[index].value;
    } else if (measuring && command->kwargs[index].value != NULL) {
      /* The measurement boundary validates backend-specific options. */
    } else {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Unknown option or missing option value");
    }
  }

  if (language != NULL && !nexus_strings_string_equals(language, "c") && !nexus_strings_string_equals(language, "go")) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Language must be c or go");
  }

  if (example && input_name != NULL) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Use either --example or --input, not both");
  }

  if (!listing) {
    number_arguments[0] = command->args[0];
    number_arguments[1] = command->args[1];
    number_arguments[2] = iteration_name;
    number_arguments[3] = sample_name;
    number_count        = worker ? 4 : 2;

    for (index = 0; index < number_count; ++index) {
      values[index] = 0;
      cursor        = number_arguments[index];

      if (*cursor == '\0') {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Year and day must be decimal numbers");
      }

      while (*cursor != '\0') {
        if (*cursor < '0' || *cursor > '9' || values[index] > 100000u) {
          return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Invalid year or day");
        }

        values[index] = (values[index] * 10u) + (uint32)(*cursor - '0');
        ++cursor;
      }
    }

    year = values[0];
    day  = values[1];

    if (year < 2015 || year > 9999 || day < 1 || day > 25) {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Year must be 2015..9999; day must be 1..25");
    }

    if (worker) {
      iterations = values[2];
      samples    = values[3];

      if (iterations > 1000000 || samples < 1 || samples > 1000 || (!profile_worker && report_name == NULL)) {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Invalid measurement controls or missing report path");
      }
    }
  }

  if (example || input_name != NULL) {
    if (example) {
      formatted = nexus_strings_string_format_with_truncation(path_buffer, sizeof(path_buffer), AOC_ROOT "/inputs/%u/day%02u_example.txt", year, day);
    } else {
      formatted = nexus_strings_string_format_with_truncation(path_buffer, sizeof(path_buffer), "%s", input_name);
    }

    if (formatted.truncated) {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Input path is too long");
    }

    input_name = path_buffer;
  }

  /* The generated registry ends with a sentinel, so it is never empty. */
  for (index = 0; index < NEXUS_ARRAY_SIZE_ELEMENTS(aoc_solutions) && aoc_solutions[index].solve != NULL; ++index) {
    if (listing) {
      error = nexus_stdio_stdout_write_formatted("%u %02u c\n", aoc_solutions[index].year, aoc_solutions[index].day);

      if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        return error;
      }
    }

    if (year == aoc_solutions[index].year && day == aoc_solutions[index].day) {
      solution = &aoc_solutions[index];
    }
  }

  if ((worker || ((running || measuring) && language != NULL && nexus_strings_string_equals(language, "c"))) && solution == NULL) {
    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "No compiled C solution; use new YEAR DAY and rebuild");
  }

  if (measuring) {
    child_arguments[0] = AOC_PYTHON;
    child_arguments[1] = AOC_ROOT "/tools/measure.py";
    child_arguments[2] = action;
    child_arguments[3] = AOC_EXECUTABLE;
    child_arguments[4] = command->args[0];
    child_arguments[5] = command->args[1];
    child_arguments[6] = "--lang";
    child_arguments[7] = language;
    child_count        = 8;

    if (language == NULL) {
      child_arguments[7] = solution != NULL ? "c" : "go";
    }

    for (index = 0; index < command->kwargs_count; ++index) {
      if (nexus_strings_string_equals(command->kwargs[index].key, "lang") || nexus_strings_string_equals(command->kwargs[index].key, "input") ||
          nexus_strings_string_equals(command->kwargs[index].key, "example")) {
        continue;
      }

      formatted = nexus_strings_string_format_with_truncation(option_names[index], sizeof(option_names[index]), "--%s", command->kwargs[index].key);

      if (formatted.truncated) {
        return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_ARGUMENT, "%s", "Option name is too long");
      }

      child_arguments[child_count++] = option_names[index];
      child_arguments[child_count++] = command->kwargs[index].value;
    }

    if (example) {
      child_arguments[child_count++] = "--example";
    } else if (input_name != NULL) {
      child_arguments[child_count++] = "--input";
      child_arguments[child_count++] = input_name;
    }

    child_arguments[child_count] = NULL;
  }

  if (!measuring) {
    child_arguments[0] = AOC_PYTHON;
    child_arguments[1] = AOC_ROOT "/tools/aoc.py";
    child_arguments[2] = listing ? "list-go" : action;
    child_arguments[3] = listing ? NULL : command->args[0];
    child_arguments[4] = listing ? NULL : command->args[1];
    child_arguments[5] = NULL;
    child_arguments[6] = NULL;
    child_arguments[7] = NULL;

    if (running) {
      if (solution == NULL || (language != NULL && nexus_strings_string_equals(language, "go"))) {
        child_arguments[2] = "run-go";
        child_arguments[5] = input_name;
      } else {
        child_arguments[2] = "prepare";
      }
    }
  }

  /* Children must never consume the next command from the REPL's stdin. */
  if (!running || solution == NULL || (language != NULL && nexus_strings_string_equals(language, "go")) || input_name == NULL) {
    options.argv              = child_arguments;
    options.envp              = NULL;
    options.working_directory = NULL;
    options.stdin_mode        = NEXUS_PROCESS_STREAM_DISCARD;
    options.stdout_mode       = NEXUS_PROCESS_STREAM_INHERIT;
    options.stderr_mode       = NEXUS_PROCESS_STREAM_INHERIT;
    error                     = nexus_stdio_stdout_flush();

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }

    error = nexus_process_spawn(&options, &process);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }

    error = nexus_process_wait(process, -1, &status, &exited);
    nexus_process_destroy(process);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }

    if (!exited || status.kind != NEXUS_PROCESS_EXIT_NORMAL || status.detail != 0) {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_CHILD, "AoC helper failed (kind %u, status %d)", (uint32)status.kind, status.detail);
    }
  }

  if (!running || solution == NULL || (language != NULL && nexus_strings_string_equals(language, "go"))) {
    return NEXUS_PROGRAM_ERROR_SUCCESS();
  }

  if (input_name == NULL) {
    formatted = nexus_strings_string_format_with_truncation(path_buffer, sizeof(path_buffer), AOC_ROOT "/inputs/%u/day%02u.txt", year, day);

    if (formatted.truncated) {
      return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Input path is too long");
    }

    input_name = path_buffer;
  }

  input_path = nexus_filesystem_path_create(input_name);
  error      = nexus_filesystem_file_open(&input_path, NFM_READ_BINARY, &file);

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    return error;
  }

  error = nexus_filesystem_file_size_get(file, &length);

  if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code || length > (uint_large)33554432) {
    close_error = nexus_filesystem_file_close(file);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return error;
    }

    if (close_error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      return close_error;
    }

    return NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Input exceeds 32 MiB");
  }

  input       = (char *)nexus_memory_allocate(length + 1);
  error       = nexus_filesystem_file_read(file, (byte *)input, length, &bytes_read, &eof);
  close_error = nexus_filesystem_file_close(file);

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    error = close_error;
  }

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code && bytes_read != length) {
    error = NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Input changed while being read");
  }

  if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
    input[length] = '\0';
    report_length = 0;

    if (!worker) {
      error = solution->solve(input, length, example);
    } else if (profile_worker) {
      if (iterations == 0) {
        iterations = 1;
      }

#if NEXUS_MEMORY_DEBUG_MODE
      /* Two snapshots bracket the solver; their difference is what it allocated. */
      if (report_name != NULL) {
        report_length = nexus_memory_summary_report(report_buffer, sizeof(report_buffer), 1);
      }
#endif

      for (iteration = 0; iteration < iterations; ++iteration) {
        error = solution->solve(input, length, example);

        if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          break;
        }
      }

      if (report_length != 0 && report_length < sizeof(report_buffer)) {
        report_length += nexus_memory_summary_report(report_buffer + report_length, sizeof(report_buffer) - report_length, 1);
      }
    } else {
      /* Warmup and calibration are separate from the retained sample batches. */
      error = solution->solve(input, length, example);

      if (iterations == 0 && error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        iterations = 1;

        for (;;) {
          started = nexus_time_get_monotonic();

          for (iteration = 0; iteration < iterations; ++iteration) {
            error = solution->solve(input, length, example);

            if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
              break;
            }
          }

          finished = nexus_time_get_monotonic();
          elapsed  = nexus_time_duration_between(started, finished);

          if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code || elapsed.nanoseconds >= 10000000 || iterations == 1000000) {
            break;
          }

          iterations = iterations > 500000 ? 1000000 : iterations * 2;
        }
      }

      nexus_memory_object_clear(durations);

      for (sample = 0; sample < samples && error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code; ++sample) {
        error = nexus_stdio_stdout_flush();

        if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          break;
        }

        started = nexus_time_get_monotonic();

        for (iteration = 0; iteration < iterations; ++iteration) {
          error = solution->solve(input, length, example);

          if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
            break;
          }
        }

        finished = nexus_time_get_monotonic();
        elapsed  = nexus_time_duration_between(started, finished);

        if (elapsed.nanoseconds <= 0) {
          error = NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Monotonic clock did not advance; increase iterations");
          break;
        }

        durations[sample] = (uint64)elapsed.nanoseconds;
      }

      if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        formatted = nexus_strings_string_format_with_truncation(
            report_buffer, sizeof(report_buffer),
            "{\"kind\":\"c-native\",\"scope\":\"solver callback including answer formatting; input preloaded\","
            "\"build_type\":\"%s\",\"memory_debug\":%u,\"iterations\":%u,\"batch_ns\":[",
            AOC_BUILD_TYPE, (unsigned)NEXUS_MEMORY_DEBUG_MODE, iterations);
        report_length = formatted.written_length;

        for (sample = 0; sample < samples; ++sample) {
          formatted = nexus_strings_string_format_with_truncation(report_buffer + report_length, sizeof(report_buffer) - report_length, "%s%llu",
                                                                  sample == 0 ? "" : ",", (unsigned long long)durations[sample]);
          report_length += formatted.written_length;
        }

        formatted = nexus_strings_string_format_with_truncation(report_buffer + report_length, sizeof(report_buffer) - report_length, "]}\n");
        report_length += formatted.written_length;
      }
    }

    if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code && report_length != 0) {
      if (report_length >= sizeof(report_buffer)) {
        report_length = sizeof(report_buffer) - 1;
      }

      input_path = nexus_filesystem_path_create(report_name);
      error      = nexus_filesystem_file_open(&input_path, NFM_WRITE_BINARY, &file);

      if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
        error       = nexus_filesystem_file_write(file, nexus_strings_string_bytes_get(report_buffer), report_length, &report_written);
        close_error = nexus_filesystem_file_close(file);

        if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
          error = close_error;
        }

        if (error->code == NEXUS_PROGRAM_ERROR_SUCCESS()->code && report_written != report_length) {
          error = NEXUS_PROGRAM_ERROR_FAILURE(GLOBAL_AOC_ERROR_INPUT, "%s", "Incomplete measurement report write");
        }
      }
    }
  }

  nexus_memory_deallocate(input);

  return error;
}

int main(int argc, char **argv) {
  AReplConfiguration configuration;
  ARepl             *repl;
  ACommandset       *commands;
  ACommand           registration;
  AParsedCommand     command;
  NexusError        *error;
  uint32             index;
  int                argument;
  char              *separator;
  char               diagnostic[8192];
  const char        *aliases[] = {"list", "new", "fetch", "run", "bench", "profile"};
  const char        *help[]    = {"list: available year/day/language entries (C entries may be stubs)",
                                  "new YEAR DAY: create a C day without overwriting a solution",
                                  "fetch YEAR DAY: download and cache input if absent",
                                  "run YEAR DAY [--lang=c|go] [--example|--input=PATH]: --example selects inputs/YEAR/dayDD_example.txt",
                                  "bench YEAR DAY [--lang=c|go] [--example|--input=PATH] [--iterations=N] [--samples=9]: timings; Go adds allocations per run",
                                  "profile YEAR DAY [--lang=c|go] [--example|--input=PATH] [--iterations=N] [--seconds=3]: hot lines, functions, allocations"};

  if (argc > 1) {
    nexus_memory_bytes_clear(&command, sizeof(command));
    command.command = argv[1];

    for (index = 0; index < 6; ++index) {
      if (nexus_strings_string_equals(command.command, aliases[index])) {
        break;
      }
    }

    if (index == 6 && !nexus_strings_string_equals(command.command, "__bench") && !nexus_strings_string_equals(command.command, "__profile")) {
      error = nexus_stdio_stderr_write_cstring("Usage: aoc [list|new|fetch|run|bench|profile YEAR DAY [--key=value ...]]\n");
      (void)error;

      return 1;
    }

    for (argument = 2; argument < argc; ++argument) {
      if (nexus_strings_string_starts_with(argv[argument], "--")) {
        if (command.kwargs_count == AGORA_COMMAND_MAX_KWARG_COUNT) {
          break;
        }

        separator = argv[argument] + 2;

        while (*separator != '\0' && *separator != '=') {
          ++separator;
        }

        if (*separator != '=' && !nexus_strings_string_equals(argv[argument] + 2, "example")) {
          break;
        }

        command.kwargs[command.kwargs_count].value = *separator == '=' ? separator + 1 : NULL;
        *separator                                 = '\0';
        command.kwargs[command.kwargs_count].key   = argv[argument] + 2;

        for (index = 0; index < command.kwargs_count; ++index) {
          if (nexus_strings_string_equals(command.kwargs[index].key, command.kwargs[command.kwargs_count].key)) {
            break;
          }
        }

        if (index != command.kwargs_count) {
          break;
        }

        ++command.kwargs_count;
      } else if (command.args_count < 2) {
        command.args[command.args_count++] = argv[argument];
      } else {
        break;
      }
    }

    if (argument != argc) {
      error = nexus_stdio_stderr_write_cstring("Too many or duplicate arguments. Use aoc with no arguments for help.\n");
      (void)error;

      return 1;
    }

    error = repl_execute(&command, NULL);

    if (error->code != NEXUS_PROGRAM_ERROR_SUCCESS()->code) {
      (void)nexus_program_errors_error_print(error, diagnostic, sizeof(diagnostic));
      error = nexus_stdio_stderr_write_formatted("%s\n", diagnostic);
      (void)error;

      return 1;
    }

    return 0;
  }

  agora_repl_configuration_initialize(&configuration);
  configuration.prompt                 = "aoc> ";
  configuration.prompt_color           = agora_color_hex_rgb_create(0x50dce0u);
  configuration.help_color             = agora_color_hex_rgb_create(0xffd166u);
  configuration.error_color            = agora_color_hex_rgb_create(0xff6b6bu);
  configuration.tab_completion_enabled = TRUE;
  repl                                 = agora_repl_create(&configuration);
  commands                             = agora_repl_commandset_create(repl);

  for (index = 0; index < 6; ++index) {
    nexus_memory_bytes_clear(&registration, sizeof(registration));
    registration.aliases[0]    = aliases[index];
    registration.aliases_count = 1;
    registration.help_text     = help[index];
    registration.executor_fn   = repl_execute;
    agora_repl_commandset_command_add(commands, registration);
  }

  agora_repl_run(repl, commands);
  agora_repl_destroy(repl);

  return 0;
}
