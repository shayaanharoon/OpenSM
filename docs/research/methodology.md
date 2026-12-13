# Scheduling experiments

M7 compares round-robin, greedy-then-oldest, oldest-ready, two-level, and adaptive memory-aware on identical assembly, inputs, and launch parameters within each profile. An independent Python oracle checks every lane's final r0. The default two repetitions must produce identical reports, including placement and counters.

The adaptive policy prefers ready compute or shared-memory instructions over ready global loads and stores when the local memory port or shared fabric is busy. After four consecutive ready cycles without issue, a warp enters the highest priority class. Ties use round-robin order. The policy remains work-conserving when only global requests are ready.

The base launch has eight blocks, four warps per block, and eight lanes per warp. Kernels encode those warp dimensions and support at most eight blocks. Each simulation starts with cold caches and measures the full launch, including input initialization. The two-SM development profile and the evaluation profiles with four SMs or eight DRAM bytes per cycle use the same four-cycle adaptive threshold. The analytical inputs require no random seed.

| Workload | Operation |
| --- | --- |
| Vector add and multiply | Coalesced global initialization and loads followed by integer arithmetic |
| Dot product and reduction | Shared-memory butterfly reduction per warp |
| Matrix multiply | Register arithmetic for two-by-two tiles |
| Prefix sum | Masked Hillis–Steele scan with block barriers |
| Histogram | Race-free gather into four bins per warp |
| Softmax shift | Signed Q4 max subtraction |
| Memory bandwidth | Four coalesced read streams and one initialization store |
| Divergent control | Even and odd arithmetic paths with reconvergence |

## Reproduce

Build OpenSM, then run from the repository root using Python 3.10 or later.

```sh
python scripts/scheduling_experiments.py run --exe build/opensm
python -m pip install -r experiments/requirements.txt
python scripts/scheduling_experiments.py plot
```

On Windows, use the path to the built executable, for example `build/Debug/opensm.exe`. The sweep uses the Python standard library. Matplotlib is needed for plotting only. Use repeated `--profile` and `--workload` options to select subsets.

The simulator's `simulate --json` report includes timing, counters, block placement, lane results, and optional trace events. The sweep writes `results/m7/summary.json` and `summary.csv`. JSON records the Git revision and dirty state, binary and input hashes, compiler metadata when available, full configuration, output checksums, and repeat count. CSV has one row per configuration, workload, and policy. Blank CSV ratios correspond to JSON nulls.

## Metrics

- IPC counts issued warp instructions per device cycle. Throughput counts verified lane outputs per device cycle and is comparable across policies for the same workload.
- Active-lane utilization divides issued active lanes by issued lane slots. Live-warp occupancy divides sampled live warp-cycles by configured warp slots across all SMs and cycles.
- Execution-unit utilization counts the interval from issue up to execution completion, with all configured SM-cycles in the denominator.
- Fairness metrics count eligible warp-cycles without issue and the longest uninterrupted ready wait. Dependency and resource stalls are reported separately.
- Cache hit rates use per-level probes. Raw traffic, coalesced transactions, bank conflicts, and barrier counts are also exported.

Plots normalize simulated cycles to round-robin within each workload and profile. The [M8 report](report.md) compares isolated ALU dependency timing with published hardware measurements.

## Local results

All 150 profile/workload/policy cases passed their lane-output oracle and repeated
exactly in the Windows MSVC Debug run. The counts below compare each policy with
round-robin across 30 workload/profile combinations.

| Policy | Fewer cycles | Equal cycles | More cycles |
| --- | ---: | ---: | ---: |
| Greedy-then-oldest | 21 | 9 | 0 |
| Oldest-ready | 18 | 12 | 0 |
| Two-level | 21 | 9 | 0 |
| Adaptive memory-aware | 0 | 30 | 0 |

The adaptive policy tied round-robin on simulated cycles for this suite. The
scheduler regression test exercises the pressure preference and its four-cycle
deferral bound directly.
