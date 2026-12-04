#pragma once

#include <nexus.h>
#include <echo.h>

#define AOC_ERROR_LIBRARY  NEXUS_PROGRAM_ERROR_LIBRARY_IDENTIFIER_CREATE('A', 'O', 'C', 'S')
#define AOC_ERROR_FACILITY NEXUS_PROGRAM_ERROR_FACILITY_IDENTIFIER_CREATE('R', 'U', 'N', 'R')
#define AOC_ERROR_LIST(X, library, facility)                                                                                                         \
  X(AOC_ERROR_ARGUMENT, 0u, 1u, library, facility)                                                                                                   \
  X(AOC_ERROR_CHILD, 0u, 2u, library, facility)                                                                                                      \
  X(AOC_ERROR_INPUT, 0u, 3u, library, facility)                                                                                                      \
  X(AOC_ERROR_UNIMPLEMENTED, 0u, 4u, library, facility)

NEXUS_ERROR_FACILITY_DEFINE(AocError, AOC_ERROR_LIBRARY, AOC_ERROR_FACILITY, AOC_ERROR_LIST)

/*
Summary: solves both parts of one day and writes answers through Nexus stdio.
Params:
  input   borrowed, NUL-terminated bytes, with the original whitespace preserved
  length  byte count excluding the appended NUL; may be zero
  example TRUE when --example selected the input; FALSE otherwise
Ownership: input expires on return; release any solver-owned scratch before returning.
Errors: return Nexus success or an explicit error, including UNIMPLEMENTED for a stub.
Thread-safety: invoked synchronously on the REPL thread; do not retain mutable state.
*/
typedef NexusError *AocSolverFn(const char *input, uint_large length, boolean example);

#ifndef AOC_TIMING_COUNT_MAX
#  define AOC_TIMING_COUNT_MAX 128
#endif

#ifndef AOC_MEMORY_REPORT_BUFFER_SIZE
#  define AOC_MEMORY_REPORT_BUFFER_SIZE 10000
#endif

typedef struct AocTiming {
  const char   *label;
  NexusDuration duration;
} AocTiming;

typedef struct AocRuntime {
  EchoRuntime *echo;
  EchoSystem  *log_system;
  EchoContext *log_context;

  uint32 day;

  NexusTime runtime_start;
  NexusTime timing_start;
  boolean   timing_active;

  AocTiming timings[AOC_TIMING_COUNT_MAX];
  uint32    timing_count;

  NexusMemoryCheckpoint *memory_checkpoint;
} AocRuntime;

static void aoc_runtime_fatal_if_not_successful(NexusError *error) {
  if (!nexus_program_errors_is_error(error, GLOBAL_NEXUS_ERROR_SUCCESS)) {
    NEXUS_PROGRAM_PANIC_ERROR(error);
  }
}

static void aoc_runtime_timings_report(AocRuntime *runtime) {
  NexusDuration total_duration;
  char          buffer[64];
  uint32        index;

  total_duration = nexus_time_duration_between(runtime->runtime_start, nexus_time_get_monotonic());

  (void)echo_notice(runtime->log_context, "========== TIMING REPORT ==========");

  for (index = 0; index < runtime->timing_count; index++) {
    (void)nexus_time_duration_format(buffer, NEXUS_SIZEOF(buffer), runtime->timings[index].duration);

    (void)echo_notice(runtime->log_context, "%-32s %s", runtime->timings[index].label, buffer);
  }

  (void)nexus_time_duration_format(buffer, NEXUS_SIZEOF(buffer), total_duration);

  (void)echo_notice(runtime->log_context, "%-32s %s", "Total execution", buffer);
}

static void aoc_runtime_memory_report(AocRuntime *runtime) {
  char        buffer[AOC_MEMORY_REPORT_BUFFER_SIZE];
  uint_large  required;
  NexusError *error;

  required = nexus_memory_summary_report_since(runtime->memory_checkpoint, buffer, NEXUS_SIZEOF(buffer), 5000);

  error = nexus_stdio_stdout_write_cstring(buffer);
  aoc_runtime_fatal_if_not_successful(error);

  if (required >= NEXUS_SIZEOF(buffer)) {
    error = nexus_stdio_stderr_write_cstring("Memory summary report truncated.\n");
    aoc_runtime_fatal_if_not_successful(error);
  }

  required = nexus_memory_leak_report_since(runtime->memory_checkpoint, buffer, NEXUS_SIZEOF(buffer));

  error = nexus_stdio_stdout_write_cstring(buffer);
  aoc_runtime_fatal_if_not_successful(error);

  if (required >= NEXUS_SIZEOF(buffer)) {
    error = nexus_stdio_stderr_write_cstring("Memory leak report truncated.\n");
    aoc_runtime_fatal_if_not_successful(error);
  }

  error = nexus_stdio_stdout_flush();
  aoc_runtime_fatal_if_not_successful(error);
}

/*
Summary: creates a solver runtime with the day supplied by CMake's source metadata.
Description: use aoc_runtime_create() from a registered solution translation unit.
Ownership: caller destroys the returned runtime with aoc_runtime_destroy.
Errors: a day outside 1..25 is a programmer error (asserts).
*/
static NEXUS_MAYBE_UNUSED AocRuntime _aoc_runtime_create(uint32 day) {
  AocRuntime runtime;

  EchoRuntimeConfiguration  configuration;
  EchoRichFileConfiguration file_configuration;
  EchoSink                 *sink;

  NexusError *error;

  NEXUS_PROGRAM_PRECONDITION(day >= 1 && day <= 25, "Invalid day");

  runtime.day = day;

  runtime.memory_checkpoint = nexus_memory_checkpoint_create();

  configuration = echo_runtime_configuration_default();
  error         = echo_runtime_create(&configuration, &runtime.echo);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_runtime_system_register(runtime.echo, "Aoc", NULL, &runtime.log_system);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_context_create(runtime.echo, runtime.log_system, &runtime.log_context);
  aoc_runtime_fatal_if_not_successful(error);

  /* Terminal sink. */
  error = echo_sink_rich_terminal_create(NULL, NULL, echo_rich_terminal_configuration_ansi_create(NTP_NANO_SECOND), &sink);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_runtime_sink_register(runtime.echo, sink);
  aoc_runtime_fatal_if_not_successful(error);

  /* Rotating file sink. */
  file_configuration.filter            = NULL;
  file_configuration.filter_user_data  = NULL;
  file_configuration.base_directory    = nexus_filesystem_path_create("logs/aoc");
  file_configuration.max_logs          = 10;
  file_configuration.display_precision = NTP_NANO_SECOND;
  file_configuration.log_prefix        = "aoc";

  error = echo_sink_rich_file_create(file_configuration, &sink);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_runtime_sink_register(runtime.echo, sink);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_nexus_assertions_callback_install(runtime.log_context);
  aoc_runtime_fatal_if_not_successful(error);

  error = echo_runtime_start(runtime.echo);
  aoc_runtime_fatal_if_not_successful(error);

  runtime.timing_count  = 0;
  runtime.timing_active = FALSE;
  runtime.runtime_start = nexus_time_get_monotonic();

  (void)echo_info(runtime.log_context, "Initialized AoC runtime.");

  return runtime;
}

#define aoc_runtime_create() _aoc_runtime_create(AOC_DAY)

static NEXUS_MAYBE_UNUSED void aoc_runtime_destroy(AocRuntime *runtime) {
  NexusError *error;

  NEXUS_PROGRAM_PRECONDITION(runtime != NULL, "Runtime must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(runtime->echo != NULL, "Runtime must be initialized");
  NEXUS_PROGRAM_ASSERT_ALWAYS(!runtime->timing_active, "An unfinished timing remains");

  aoc_runtime_timings_report(runtime);

  (void)echo_info(runtime->log_context, "Deinitializing AoC runtime...");

  error = echo_runtime_close(runtime->echo);

  echo_nexus_assertions_callback_uninstall();

  echo_context_destroy(runtime->log_context);
  echo_runtime_destroy(runtime->echo);

  runtime->echo        = NULL;
  runtime->log_system  = NULL;
  runtime->log_context = NULL;

  aoc_runtime_fatal_if_not_successful(error);

  aoc_runtime_memory_report(runtime);

  nexus_memory_checkpoint_destroy(runtime->memory_checkpoint);
  runtime->memory_checkpoint = NULL;
}

/*
Summary: reports a part's answer using the runtime's automatically assigned day.
Ownership: runtime and format are borrowed for this call.
Errors: NULL runtime or format, an invalid runtime day or part, and a result
  exceeding the formatting buffer are programmer errors (asserts).
*/
static NEXUS_MAYBE_UNUSED void aoc_runtime_result_report(AocRuntime *runtime, uint32 part, const char *format, ...) {
  char                    buffer[ECHO_MESSAGE_LENGTH_MAX / 2];
  va_list                 arguments;
  NexusStringFormatResult result;

  NEXUS_PROGRAM_PRECONDITION(runtime != NULL, "Runtime must not be NULL");
  NEXUS_PROGRAM_PRECONDITION(runtime->day >= 1 && runtime->day <= 25, "Invalid day");
  NEXUS_PROGRAM_PRECONDITION(part == 1 || part == 2, "Invalid part");
  NEXUS_PROGRAM_PRECONDITION(format != NULL, "Format must not be NULL");

  va_start(arguments, format);
  result = nexus_strings_vstring_format_with_truncation(buffer, NEXUS_SIZEOF(buffer), format, arguments);
  va_end(arguments);

  NEXUS_PROGRAM_PRECONDITION(!result.truncated, "Result exceeds buffer capacity");

  (void)echo_notice(runtime->log_context, "Day %02u | Part %u | Result: %s", runtime->day, part, buffer);
}

static NEXUS_MAYBE_UNUSED void aoc_runtime_timing_start(AocRuntime *runtime, const char *label) {
  NEXUS_PROGRAM_ASSERT_ALWAYS(runtime != NULL, "Runtime must not be NULL");
  NEXUS_PROGRAM_ASSERT_ALWAYS(label != NULL, "Label must not be NULL");
  NEXUS_PROGRAM_ASSERT_ALWAYS(!runtime->timing_active, "A timing is already active");
  NEXUS_PROGRAM_ASSERT_ALWAYS(runtime->timing_count < AOC_TIMING_COUNT_MAX, "Timing capacity exceeded");

  runtime->timings[runtime->timing_count].label = label;
  runtime->timing_active                        = TRUE;
  runtime->timing_start                         = nexus_time_get_monotonic();
}

static NEXUS_MAYBE_UNUSED NexusDuration aoc_runtime_timing_stop(AocRuntime *runtime) {
  NexusTime     end;
  NexusDuration duration;

  end = nexus_time_get_monotonic();

  NEXUS_PROGRAM_ASSERT_ALWAYS(runtime != NULL, "Runtime must not be NULL");
  NEXUS_PROGRAM_ASSERT_ALWAYS(runtime->timing_active, "No active timing");

  duration = nexus_time_duration_between(runtime->timing_start, end);

  runtime->timings[runtime->timing_count].duration = duration;
  runtime->timing_count++;
  runtime->timing_active = FALSE;

  return duration;
}
