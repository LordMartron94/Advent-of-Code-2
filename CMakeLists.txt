cmake_minimum_required(VERSION 3.20)

if(NOT TARGET Agora::Agora)
    message(FATAL_ERROR "Build AoC from MergeSource: make TARGET=aoc")
endif()

find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB_RECURSE aoc_day_sources CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/solutions/*.c")
set(aoc_declarations "")
set(aoc_entries "")
foreach(source IN LISTS aoc_day_sources)
    file(RELATIVE_PATH relative "${CMAKE_CURRENT_SOURCE_DIR}/solutions" "${source}")
    if(NOT relative MATCHES "^([0-9][0-9][0-9][0-9])/day([0-9][0-9])/a_y([0-9][0-9][0-9][0-9])_day([0-9][0-9])\\.c$")
        message(FATAL_ERROR "Invalid AoC source path: ${relative}")
    endif()
    set(year "${CMAKE_MATCH_1}")
    set(day "${CMAKE_MATCH_2}")
    if(NOT year STREQUAL CMAKE_MATCH_3 OR NOT day STREQUAL CMAKE_MATCH_4)
        message(FATAL_ERROR "AoC source name and directory disagree: ${relative}")
    endif()
    string(REGEX REPLACE "^0" "" day_number "${day}")
    if(year LESS 2015 OR day_number LESS 1 OR day_number GREATER 25)
        message(FATAL_ERROR "Invalid AoC year/day: ${relative}")
    endif()
    set_property(SOURCE "${source}" APPEND PROPERTY COMPILE_DEFINITIONS "AOC_DAY=${day_number}")
    string(APPEND aoc_declarations "extern AocSolverFn aoc_y${year}_day${day}_solve;\n")
    string(APPEND aoc_entries "  {${year}, ${day_number}, aoc_y${year}_day${day}_solve},\n")
endforeach()
file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated")
configure_file(src/a_registry.h.in generated/a_registry.h @ONLY)

add_executable(aoc src/a_repl.c ${aoc_day_sources})
target_include_directories(aoc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(aoc PRIVATE
    AOC_ROOT="${CMAKE_CURRENT_SOURCE_DIR}"
    AOC_PYTHON="${Python3_EXECUTABLE}"
    AOC_EXECUTABLE="$<TARGET_FILE:aoc>"
    AOC_BUILD_TYPE="${CMAKE_BUILD_TYPE}")
# Release keeps line information so `profile` can name hot source lines.
set(aoc_line_information "$<$<AND:$<CONFIG:Release>,$<C_COMPILER_ID:GNU,Clang>>:-g>")
target_compile_options(aoc PRIVATE "${aoc_line_information}")
target_link_libraries(aoc PRIVATE MergeSource::Options
    Nexus::Nexus Echo::Echo Blaze::Blaze Agora::Agora)

if(BUILD_TESTING)
    add_test(NAME aoc_runner_tests COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_runner.py" "$<TARGET_FILE:aoc>"
        "$<TARGET_FILE:aoc_measure_test_runner>")
    set_tests_properties(aoc_runner_tests PROPERTIES TIMEOUT 90)

    # A synthetic workload exercises dispatch and measurements without implementing a puzzle.
    # Compile the actual starting template as well, including a zero-padded day.
    set(YEAR "2099")
    set(DAY "08")
    configure_file(templates/a_day.c.in generated/a_y2099_day08.c @ONLY)
    set_property(SOURCE "${CMAKE_CURRENT_BINARY_DIR}/generated/a_y2099_day08.c"
        APPEND PROPERTY COMPILE_DEFINITIONS AOC_DAY=8)
    set_property(SOURCE tests/fixtures/a_y2099_day25.c APPEND PROPERTY COMPILE_DEFINITIONS AOC_DAY=25)
    set(aoc_declarations "extern AocSolverFn aoc_y2099_day25_solve;\nextern AocSolverFn aoc_y2099_day08_solve;\n")
    set(aoc_entries "  {2099, 25, aoc_y2099_day25_solve},\n  {2099, 8, aoc_y2099_day08_solve},\n")
    configure_file(src/a_registry.h.in generated/a_test_registry.h @ONLY)
    add_executable(aoc_measure_test_runner src/a_repl.c tests/fixtures/a_y2099_day25.c
        "${CMAKE_CURRENT_BINARY_DIR}/generated/a_y2099_day08.c")
    target_include_directories(aoc_measure_test_runner PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_definitions(aoc_measure_test_runner PRIVATE
        AOC_ROOT="${CMAKE_CURRENT_SOURCE_DIR}" AOC_PYTHON="${Python3_EXECUTABLE}"
        AOC_EXECUTABLE="$<TARGET_FILE:aoc_measure_test_runner>" AOC_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
        AOC_REGISTRY_HEADER="a_test_registry.h")
    target_compile_options(aoc_measure_test_runner PRIVATE "${aoc_line_information}")
    target_link_libraries(aoc_measure_test_runner PRIVATE MergeSource::Options
        Nexus::Nexus Echo::Echo Blaze::Blaze Agora::Agora)
    add_test(NAME aoc_measure_tests COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_measure.py" "$<TARGET_FILE:aoc_measure_test_runner>" "$<TARGET_FILE:aoc>")
    set_tests_properties(aoc_measure_tests PROPERTIES TIMEOUT 180)
endif()
