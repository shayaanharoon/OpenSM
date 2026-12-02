# Changelog

## 0.1.0 — M1

- Added an assembly parser with typed operands, labels, register validation, and source diagnostics.
- Added a deterministic single-warp reference with integer instructions, uniform branches, aligned flat global memory, and a bounded instruction count.
- Added `opensm run`, strict JSON configuration validation, a runnable assembly example, and GoogleTest instruction coverage.

## 0.0.1 — M0

- Established the repository layout, C++20 CMake build, and MIT license.
- Added CLI help and version reporting, argument error handling, and CTest smoke coverage.
- Configured a GitHub Actions matrix for Linux GCC, Linux Clang with sanitizers and static analysis, and Windows MSVC.
- Added draft JSON profiles and specifications for the ISA, architecture, timing, scheduling, memory, counters, validation, and experiment methodology.
