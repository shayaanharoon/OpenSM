# Roadmap

Each milestone requires a specification update, implementation, and passing verification at its stated scope.

| Milestone | Scope | Exit evidence |
| --- | --- | --- |
| M0 | Repository, specifications, C++20 build, CLI, and CI configuration | Build and CLI smoke tests pass locally |
| M1 | Assembly parser, functional reference, integer instructions, uniform branches, flat global memory | GoogleTest instruction cases, parser and config rejection tests, deterministic final states |
| M2 | Single-SM, single-warp cycle model with one in-flight instruction and configurable execution latency | Functional differential tests and hand-derived issue and retirement traces |
| M3 | Resident warps, issue arbitration, scoreboard, and scheduling | Hand-derived RAW and structural stall cases, deterministic policy selection tests |
| M4 | Divergence, reconvergence, and block barriers | Nested divergence, barrier generation, and deadlock tests |
| M5 | Timed loads and stores, coalescing, shared banks, L1/L2, and DRAM | Memory consistency litmus tests and transaction, cache, and service timing checks |
| M6 | Multiple SMs, block dispatch, and contention | Placement, resource accounting, and inter-SM determinism tests |
| M7 | Workloads, five-policy evaluation, JSON/CSV output, and plots | Reproducible sweeps with checked outputs and documented trade-offs |
| M8 | External comparison, research report, and release | Matched comparisons with explicit modeling differences and reproducible release evidence |

M3 implements round-robin, greedy-then-oldest, oldest-ready, and two-level scheduling. M7 adds adaptive memory-aware scheduling and compares all five policies across ten workloads and three profiles.

Workload sequence is vector addition, vector multiplication, dot product, reduction, matrix multiplication, prefix sum, histogram, softmax-related primitives, memory bandwidth, and divergent control flow. Advance only when required semantics are available. Histogram needs a race-free algorithm or a documented atomic extension. Softmax primitives start with supported integer or fixed-point stages. Any further numeric extension needs its own specification and tests.

M8 has a [published-hardware comparison](docs/research/report.md) and a
[local release package](docs/research/release.md). A matched Accel-Sim run and
remote release remain open.
