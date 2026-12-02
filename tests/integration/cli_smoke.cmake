set(usage "Usage: opensm [--help | --version | run <program.osm> [--config <config.json>]]\n")
set(expected_exit 0)
set(expected_stdout "")
set(expected_stderr "")

if(CASE STREQUAL "default")
    set(expected_stdout "${usage}")
elseif(CASE STREQUAL "help")
    set(args --help)
    set(expected_stdout "${usage}")
elseif(CASE STREQUAL "version")
    set(args --version)
    set(expected_stdout "OpenSM ${VERSION}\n")
elseif(CASE STREQUAL "invalid")
    set(args --invalid)
    set(expected_exit 2)
    set(expected_stderr "${usage}")
elseif(CASE STREQUAL "run")
    set(args run "${PROJECT_ROOT}/examples/sum.osm" --config "${PROJECT_ROOT}/configs/minimal.json")
    set(expected_stdout "Executed warp instructions: 4\n")
    foreach(lane RANGE 0 7)
        string(APPEND expected_stdout "lane ${lane} r0 = 42\n")
    endforeach()
elseif(CASE STREQUAL "invalid_config")
    set(args run "${PROJECT_ROOT}/examples/sum.osm" --config "${PROJECT_ROOT}/configs/baseline.json")
    set(expected_exit 1)
    set(expected_stderr "opensm: M1 requires one SM and one resident warp per SM\n")
elseif(CASE STREQUAL "missing_file")
    set(absent_program "${PROJECT_ROOT}/examples/does-not-exist.osm")
    set(args run "${absent_program}")
    set(expected_exit 1)
    set(expected_stderr "opensm: cannot open '${absent_program}'\n")
else()
    message(FATAL_ERROR "Unknown test case: ${CASE}")
endif()

execute_process(
    COMMAND "${EXECUTABLE}" ${args}
    RESULT_VARIABLE actual_exit
    OUTPUT_VARIABLE actual_stdout
    ERROR_VARIABLE actual_stderr
    TIMEOUT 10
)
if(NOT actual_exit STREQUAL "${expected_exit}"
   OR NOT actual_stdout STREQUAL "${expected_stdout}"
   OR NOT actual_stderr STREQUAL "${expected_stderr}")
    message(FATAL_ERROR
        "Unexpected result for ${CASE}: exit=${actual_exit}, "
        "stdout=[${actual_stdout}], stderr=[${actual_stderr}]")
endif()
