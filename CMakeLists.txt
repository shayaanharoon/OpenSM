cmake_minimum_required(VERSION 3.22)
project(OpenSM VERSION 0.0.1 LANGUAGES CXX)

option(OPENSM_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OPENSM_ENABLE_CLANG_TIDY "Run clang-tidy during compilation" OFF)

include(cmake/CompilerOptions.cmake)

add_executable(opensm src/main.cpp)
target_compile_features(opensm PRIVATE cxx_std_20)
set_target_properties(opensm PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(opensm PRIVATE OPENSM_VERSION="${PROJECT_VERSION}")
opensm_configure_target(opensm)

include(CTest)
if(BUILD_TESTING)
    foreach(case IN ITEMS default help version invalid)
        add_test(
            NAME cli.${case}
            COMMAND "${CMAKE_COMMAND}"
                "-DEXECUTABLE=$<TARGET_FILE:opensm>"
                "-DCASE=${case}"
                "-DVERSION=${PROJECT_VERSION}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/integration/cli_smoke.cmake"
        )
    endforeach()
endif()
