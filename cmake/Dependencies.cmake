include(FetchContent)

if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()

FetchContent_Declare(
    nlohmann_json
    URL https://codeload.github.com/nlohmann/json/tar.gz/refs/tags/v3.12.0
    URL_HASH SHA256=4b92eb0c06d10683f7447ce9406cb97cd4b453be18d7279320f7b2f025c10187
)
FetchContent_MakeAvailable(nlohmann_json)

function(opensm_add_googletest)
    set(gtest_force_shared_crt ON CACHE BOOL "Use the same MSVC runtime as OpenSM")
    set(INSTALL_GTEST OFF CACHE BOOL "Disable installation of GoogleTest")
    set(BUILD_GMOCK OFF CACHE BOOL "Build only the GoogleTest framework")
    FetchContent_Declare(
        googletest
        URL https://codeload.github.com/google/googletest/tar.gz/refs/tags/v1.17.0
        URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
    )
    FetchContent_MakeAvailable(googletest)
endfunction()
