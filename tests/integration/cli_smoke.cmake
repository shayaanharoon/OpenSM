set(usage "Usage: opensm [--help | --version | run <program.osm> [--config <config.json>]\n              | simulate <program.osm> [--config <config.json>] [--trace] [--json]]\n")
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
elseif(CASE STREQUAL "simulate")
    set(args simulate "${PROJECT_ROOT}/examples/timed_multiply.osm" --trace
             --config "${PROJECT_ROOT}/configs/timed.json")
    string(CONCAT expected_stdout
        "Simulated cycles: 8\n"
        "Issued warp instructions: 4\n"
        "Retired warp instructions: 4\n"
        "In-flight stall cycles: 3\n"
        "cycle 0 issue pc 0\n"
        "cycle 1 retire pc 0\n"
        "cycle 1 issue pc 1\n"
        "cycle 2 retire pc 1\n"
        "cycle 2 issue pc 2\n"
        "cycle 6 retire pc 2\n"
        "cycle 6 issue pc 3\n"
        "cycle 7 retire pc 3\n")
    foreach(lane RANGE 0 7)
        string(APPEND expected_stdout "lane ${lane} r0 = 42\n")
    endforeach()
elseif(CASE STREQUAL "simulate_default")
    set(args simulate "${PROJECT_ROOT}/examples/timed_multiply.osm")
    string(CONCAT expected_stdout
        "Simulated cycles: 7\n"
        "Issued warp instructions: 4\n"
        "Retired warp instructions: 4\n"
        "In-flight stall cycles: 2\n")
    foreach(lane RANGE 0 7)
        string(APPEND expected_stdout "lane ${lane} r0 = 42\n")
    endforeach()
elseif(CASE STREQUAL "timed_config_in_functional_mode")
    set(args run "${PROJECT_ROOT}/examples/timed_multiply.osm"
             --config "${PROJECT_ROOT}/configs/timed.json")
    set(expected_exit 1)
    set(expected_stderr "opensm: unknown configuration field 'timing'\n")
elseif(CASE STREQUAL "simulate_multiwarp")
    set(args simulate "${PROJECT_ROOT}/examples/timed_multiply.osm"
             --config "${PROJECT_ROOT}/configs/multiwarp.json" --trace)
    string(CONCAT expected_stdout
        "Simulated cycles: 12\n"
        "Issued warp instructions: 8\n"
        "Retired warp instructions: 8\n"
        "No-issue cycles: 3\n"
        "RAW warp-cycles: 0\n"
        "WAW warp-cycles: 0\n"
        "Control warp-cycles: 4\n"
        "Structural warp-cycles: 2\n"
        "cycle 0 issue warp 0 pc 0\n"
        "cycle 1 retire warp 0 pc 0\n"
        "cycle 1 issue warp 1 pc 0\n"
        "cycle 2 retire warp 1 pc 0\n"
        "cycle 2 issue warp 0 pc 1\n"
        "cycle 3 retire warp 0 pc 1\n"
        "cycle 3 issue warp 1 pc 1\n"
        "cycle 4 retire warp 1 pc 1\n"
        "cycle 4 issue warp 0 pc 2\n"
        "cycle 7 retire warp 0 pc 2\n"
        "cycle 7 issue warp 1 pc 2\n"
        "cycle 8 issue warp 0 pc 3\n"
        "cycle 9 retire warp 0 pc 3\n"
        "cycle 10 retire warp 1 pc 2\n"
        "cycle 10 issue warp 1 pc 3\n"
        "cycle 11 retire warp 1 pc 3\n")
    foreach(id RANGE 0 1)
        string(APPEND expected_stdout "warp ${id}\n")
        foreach(lane RANGE 0 7)
            string(APPEND expected_stdout "lane ${lane} r0 = 42\n")
        endforeach()
    endforeach()
elseif(CASE STREQUAL "simulate_divergence")
    set(args simulate "${PROJECT_ROOT}/examples/divergence.osm"
             --config "${PROJECT_ROOT}/configs/divergence.json")
    string(CONCAT expected_stdout
        "Simulated cycles: 17\nIssued warp instructions: 16\nRetired warp instructions: 16\n"
        "No-issue cycles: 0\nRAW warp-cycles: 0\nWAW warp-cycles: 0\n"
        "Control warp-cycles: 0\nStructural warp-cycles: 0\n"
        "lane 0 r0 = 12\nlane 1 r0 = 12\nlane 2 r0 = 21\nlane 3 r0 = 31\n")
elseif(CASE STREQUAL "simulate_memory")
    set(args simulate "${PROJECT_ROOT}/examples/memory_roundtrip.osm"
             --config "${PROJECT_ROOT}/configs/memory.json")
    string(CONCAT expected_stdout
        "Simulated cycles: 116\nIssued warp instructions: 10\nRetired warp instructions: 10\n"
        "No-issue cycles: 105\nRAW warp-cycles: 0\nWAW warp-cycles: 0\n"
        "Control warp-cycles: 0\nStructural warp-cycles: 0\nMemory warp-cycles: 105\n"
        "Global instructions: 3\nGlobal transactions: 3\nL1 hits: 1\nL1 misses: 2\n"
        "L2 hits: 0\nL2 misses: 2\nDRAM read bytes: 32\nDRAM write bytes: 32\n"
        "Shared instructions: 2\nShared conflict cycles: 2\n")
    foreach(lane RANGE 0 7)
        string(APPEND expected_stdout "lane ${lane} r0 = 42\n")
    endforeach()
elseif(CASE STREQUAL "simulate_grid")
    set(args simulate "${PROJECT_ROOT}/examples/grid_dispatch.osm"
             --config "${PROJECT_ROOT}/configs/grid.json")
    string(CONCAT expected_stdout
        "Simulated cycles: 5\nIssued warp instructions: 6\nRetired warp instructions: 6\n"
        "No-issue SM-cycles: 0\nRAW warp-cycles: 0\nWAW warp-cycles: 0\n"
        "Control warp-cycles: 0\nStructural warp-cycles: 0\n"
        "block 0 sm 0 admitted 0 completed 2\nlane 0 r0 = 0\n"
        "block 1 sm 1 admitted 0 completed 2\nlane 0 r0 = 1\n"
        "block 2 sm 0 admitted 2 completed 4\nlane 0 r0 = 2\n")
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
