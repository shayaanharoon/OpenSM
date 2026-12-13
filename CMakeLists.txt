cmake_minimum_required(VERSION 3.22)
project(OpenSM VERSION 0.8.0 LANGUAGES CXX)

option(OPENSM_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OPENSM_ENABLE_CLANG_TIDY "Run clang-tidy during compilation" OFF)

include(cmake/CompilerOptions.cmake)
include(cmake/Dependencies.cmake)

add_library(opensm_model STATIC
    src/isa/program.cpp
    src/core/functional.cpp
    src/core/config.cpp
    src/core/cycle.cpp
    src/core/timed_memory.cpp
    src/scheduler/warp_scheduler.cpp
)
target_include_directories(opensm_model PUBLIC include)
target_compile_features(opensm_model PUBLIC cxx_std_20)
target_link_libraries(opensm_model PRIVATE nlohmann_json::nlohmann_json)
opensm_configure_target(opensm_model)

add_executable(opensm src/main.cpp src/cycle_report.cpp)
target_link_libraries(opensm PRIVATE opensm_model nlohmann_json::nlohmann_json)
target_compile_definitions(opensm PRIVATE OPENSM_VERSION="${PROJECT_VERSION}")
opensm_configure_target(opensm)

install(TARGETS opensm RUNTIME DESTINATION bin COMPONENT runtime)
install(FILES README.md LICENSE CHANGELOG.md ROADMAP.md CONTRIBUTING.md DESTINATION . COMPONENT runtime)
install(DIRECTORY configs examples benchmarks docs experiments
        DESTINATION . COMPONENT runtime PATTERN ".gitkeep" EXCLUDE)
install(FILES scripts/scheduling_experiments.py scripts/compare_instruction_latency.py
        DESTINATION scripts COMPONENT runtime)
install(FILES "${nlohmann_json_SOURCE_DIR}/LICENSE.MIT"
        DESTINATION licenses RENAME nlohmann-json.txt COMPONENT runtime)

set(CPACK_GENERATOR "ZIP")
set(CPACK_PACKAGE_VENDOR "OpenSM")
set(CPACK_COMPONENTS_ALL runtime)
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_COMPONENTS_GROUPING ALL_COMPONENTS_IN_ONE)
include(CPack)

include(CTest)
if(BUILD_TESTING)
    opensm_add_googletest()
    add_executable(opensm_tests tests/unit/program_test.cpp tests/unit/functional_test.cpp
                    tests/unit/config_test.cpp tests/unit/cycle_test.cpp
                    tests/unit/scheduler_test.cpp tests/unit/sm_test.cpp tests/unit/control_test.cpp
                    tests/unit/memory_test.cpp tests/unit/grid_test.cpp)
    target_link_libraries(opensm_tests PRIVATE opensm_model GTest::gtest_main)
    opensm_configure_target(opensm_tests)
    include(GoogleTest)
    gtest_discover_tests(opensm_tests DISCOVERY_MODE PRE_TEST)

    foreach(case IN ITEMS
            default help version invalid run invalid_config missing_file
            simulate simulate_default timed_config_in_functional_mode simulate_multiwarp
            simulate_divergence simulate_memory simulate_grid)
        add_test(
            NAME cli.${case}
            COMMAND "${CMAKE_COMMAND}"
                "-DEXECUTABLE=$<TARGET_FILE:opensm>"
                "-DCASE=${case}"
                "-DVERSION=${PROJECT_VERSION}"
                "-DPROJECT_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/cli_smoke.cmake"
        )
    endforeach()

    find_package(Python3 3.10 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(
            NAME research.dependent_issue
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/compare_instruction_latency.py"
                --exe "$<TARGET_FILE:opensm>"
                --output "${CMAKE_CURRENT_BINARY_DIR}/latency-smoke"
        )
        add_test(
            NAME benchmarks.scheduling_smoke
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/scripts/scheduling_experiments.py"
                run --exe "$<TARGET_FILE:opensm>" --profile baseline
                --workload prefix_sum --workload memory_bandwidth
                --output "${CMAKE_CURRENT_BINARY_DIR}/benchmark-smoke"
        )
    endif()
endif()
