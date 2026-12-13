# Product and engineering requirements

| ID | Requirement | Acceptance evidence |
| --- | --- | --- |
| P1 | Execute human-readable OpenSM assembly using a documented custom ISA | Accepted and rejected assembly examples, architectural state assertions |
| P2 | Support controlled SIMT scheduling and memory experiments | Same workload and configuration inputs across policies, with machine-readable metadata and counters |
| P3 | Make results repeatable for a pinned revision and input set | Repeated runs produce identical architectural state, counters, and canonical trace order |
| E1 | Parameterize SM count, warp size, residency, unit latency, and memory parameters | Configuration boundary and invalid-value tests as each parameter becomes operational |
| E2 | Model latencies, structural hazards, dependencies, divergence, barriers, and memory contention | Feature-level fixtures plus cycle assertions from hand-derived schedules |
| E3 | Build on Linux and native Windows with C++20 and support Linux toolchains under WSL2 | CI on Linux and Windows and a recorded WSL2 build when a runner is available |
| E4 | Use a functional reference independent of the cycle engine's state updates | Differential tests over deterministic, data-race-free workloads |
| E5 | Export counters and optional traces for external analysis | JSON and CSV schema tests, reproducible Python and Matplotlib analysis |

M6 adds deterministic multi-SM block dispatch and shared fabric contention. M5 supplies the timed memory hierarchy, and M4 supplies masked control flow and barriers. The [validation plan](../validation/plan.md) separates M1 functional correctness, M2 timing checks, and later external calibration.
