# Verification and validation plan

| Evidence | Question | Method |
| --- | --- | --- |
| Functional correctness | Does the ISA produce the specified architectural state? | Hand-checked opcode tests and differential comparisons against the independent functional reference |
| Internal timing validation | Does the cycle engine implement its documented timing rules? | Hand-calculated microbenchmarks with exact issues, completions, stalls, and termination cycles |
| External simulator calibration | How does the model compare on matched behavior to a published or external model? | State correspondence and configuration mapping first, then quantified discrepancies and documented assumptions |

| Milestone | Required cases |
| --- | --- |
| M0 | Process exit code, stdout, and stderr for default use, help, version, and invalid argument |
| M1 | Opcode boundaries, register and predicate state, memory alignment and bounds, parser diagnostics, config validation, deterministic functional runs |
| M2 | Exact issue and retirement cycles, configurable ALU/multiply/control latency, in-flight stalls, bounded loops, trace invariance, and differential final state over every timed opcode |
| M3 | Exact RAW, WAW, control and structural stalls, predicate hazards, deterministic per-warp issue and retirement, and final-state comparison for every policy |
| M4 | Uniform and divergent paths, nested reconvergence, masked writes, barrier arrival and generation, deadlock versus long-latency progress |
| M5 | Coalescing, shared bank conflicts, cache hit/miss and replacement, cross-warp visibility at a barrier, exact DRAM service, and masked access |
| M6 | Exact placement and completion cycles, deterministic traces, shared L2 and DRAM contention, private L1 reuse, and block-local barriers and shared memory |
| M7 | Independent lane-output oracles, repeatable scheduling sweeps, metrics, and JSON/CSV exports |
| M8 | External comparisons and release evidence |

Keep timing fixtures small enough to annotate each cycle. Put independent expectations in the test data or test comments and record intermediate events for diagnosis. For differential tests, compare active lane register and predicate state plus defined memory outputs. Avoid racy programs until the memory model assigns defined outcomes. Use fixed seeds for generated test cases and report seeds when a failure occurs.

The [M8 report](../research/report.md) records an external comparison of isolated
dependent issue timing. CTest exercises the trace runner when Python 3.10 or
later is available. Its pass condition uses the OpenSM timing contract and verified
lane results. Published GPU values are comparison data. Simulator-to-simulator
calibration and hardware kernel correlation require separate evidence.
