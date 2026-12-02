# Scheduling experiment methodology

Compare round-robin, greedy-then-oldest, oldest-ready, two-level, and adaptive memory-aware using the same assembly, inputs, configurations, and launch settings. Validate functional outputs against the reference before comparing performance. Include compute-bound, memory-bound, and mixed workloads plus targeted divergence and bandwidth microbenchmarks.

For each run, record the Git revision and dirty state, build type and compiler, configuration and workload content hashes, policy parameters, input seed if used, and metric schema version. Record cache initial state, warm-up treatment, and the measurement boundary. Start with cold full-run measurements unless the experiment explicitly uses a warm-up. Repeated deterministic runs should agree exactly; use workload/input sweeps to study sensitivity.

Compare cycles, IPC, throughput in workload units per simulated cycle, stall reasons, eligible-warp waiting time, and execution-unit utilization. Include occupancy, active-lane utilization, cache behavior, and traffic to explain observed differences. Large per-warp variations may be hidden by aggregate IPC. Before tuning the adaptive policy, earmark separate configurations or workload inputs for evaluation. Report regressions and parameter sensitivity along with improvements.

Export machine-readable JSON and CSV and use versioned Python/Matplotlib scripts to regenerate tables and plots from those exports. Report raw counts with ratios. External comparisons require matching workload computations, identifying architecture differences, and describing the metrics that are comparable. M0 has no benchmark data.
