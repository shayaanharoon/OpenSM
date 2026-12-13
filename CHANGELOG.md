# Changelog

## 0.8.0 — M8 release candidate

- Added a dependent-issue comparison with published V100 and T4 measurements.
- Added a release ZIP with the simulator, research report, and experiment inputs.

## 0.7.0 — M7

- Added adaptive memory-aware scheduling and execution and fairness counters.
- Added ten benchmark workloads, independent result oracles, repeatability checks, and JSON/CSV export and plotting.

## 0.6.0 — M6

- Added shared-clock multi-SM dispatch, per-block barriers and shared memory, and block placement reports.
- Added private L1 caches with a shared L2 and DRAM fabric, plus fabric stall accounting.
- Added BLOCKID and WARPID, exact dispatch and contention tests, and a runnable grid profile.

## 0.5.0 — M5

- Added timed word accesses, global coalescing, direct-mapped L1/L2, and serialized DRAM service.
- Added banked block-shared memory, memory stall counters, and a cross-warp visibility test.

## 0.4.0 — M4

- Added lane IDs, annotated SIMT branches, masked writeback, and nested reconvergence.
- Added block barrier generations, wait counters, and deadlock diagnostics.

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
