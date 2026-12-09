# Changelog

## 0.3.0 — M3

- Added multiple resident warps, integer and predicate scoreboards, and independent non-pipelined ALU, multiply, and control units.
- Added round-robin, greedy-then-oldest, oldest-ready, and two-level arbitration, with per-warp traces and classified stall counts.
- Added exact multi-warp timing tests and differential checks against the functional reference for every scheduler.

## 0.2.0 — M2

- Added the single-warp SM cycle engine with configurable latency, retirement-before-issue ordering, a cycle budget, and optional event traces.
- Added `opensm simulate`, a timing profile, and a timed multiply example.
- Added hand-calculated cycle tests and differential tests against the M1 functional reference.

## 0.1.0 — M1

- Added an assembly parser with typed operands, labels, register validation, and source diagnostics.
- Added a deterministic single-warp reference with integer instructions, uniform branches, aligned flat global memory, and a bounded instruction count.
- Added `opensm run`, strict JSON configuration validation, a runnable assembly example, and GoogleTest instruction coverage.

## 0.0.1 — M0

- Established the repository layout, C++20 CMake build, and MIT license.
- Added CLI help and version reporting, argument error handling, and CTest smoke coverage.
- Configured a GitHub Actions matrix for Linux GCC, Linux Clang with sanitizers and static analysis, and Windows MSVC.
- Added draft JSON profiles and specifications for the ISA, architecture, timing, scheduling, memory, counters, validation, and experiment methodology.
