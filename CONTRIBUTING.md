# Contributing

Work in milestone-sized changes. Describe the problem and architectural alternatives, update the relevant specification, implement the smallest useful increment, and verify it. Include expected and observed behavior in the change summary. Record decisions that affect architectural semantics or experiment comparability in `docs/adr/`.

Use C++20 with compiler extensions disabled. Keep host execution time out of simulation state. Apply the checked-in formatting configuration with `clang-format -i src/main.cpp`. To validate without editing, use `clang-format --dry-run --Werror src/main.cpp`.

Run the build and CTest commands from the [README](README.md). On Linux or WSL2 with Clang and clang-tidy installed, use a separate build directory for ASan, UBSan, and static analysis.

```sh
cmake -S . -B build-clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug \
  -DOPENSM_ENABLE_SANITIZERS=ON -DOPENSM_ENABLE_CLANG_TIDY=ON
cmake --build build-clang --parallel
ctest --test-dir build-clang --output-on-failure --no-tests=error
```

M0 uses CTest to exercise the executable as a subprocess. Introduce GoogleTest in M1 with the first instruction tests. Add regression tests when fixing architectural behavior or timing. Use synthetic programs, public material with compatible terms, and independently authored implementations. Include hand-derived expectations with timing tests.
