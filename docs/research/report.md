# OpenSM research report

## Research questions

1. How do scheduling policies affect simulated execution time when OpenSM runs
   the same program, launch, and memory configuration?
2. How far are OpenSM's default integer dependency intervals from published
   measurements of analogous native GPU instructions?

The first question uses controlled experiments within OpenSM. The second
compares a single timing quantity across independently defined architectures.

## Scheduling results

The M7 matrix has ten workloads, three profiles, and five policies. Each case
ran twice and reproduced its counters, placement, and final lane outputs.
An independent Python oracle verified those outputs. Among 30 pairs per policy,
greedy-then-oldest and two-level scheduling each reduced simulated cycles in
21 cases relative to round-robin. Oldest-ready reduced cycles in 18. Adaptive
memory-aware scheduling tied round-robin in all 30. The preference can affect
issue order only when eligible warps compete under memory pressure. The suite
does not establish how often such arbitration occurred or isolate its effect on
application performance. [Workloads and reproduction commands](methodology.md)

## External comparison

The OpenSM experiment uses one SM, one block, and one eight-lane warp in
scheduled mode. Each program initializes two operands, executes 16 instances
of a single opcode with a loop-carried register dependence expressed as an
unrolled chain, then halts. The runner measures all 15 adjacent issue gaps
inside the chain and checks each lane's final result with independent Python
arithmetic modulo 2^32. Initialization, HALT, and program launch are outside the
measured interval. The ALU and multiplier retain their default latencies.
A single dependent warp removes memory, issue contention, and latency hiding
from this comparison.

The external values come from Jia et al., Table 4.1 of *Dissecting the NVidia
Turing T4 GPU via Microbenchmarking*. The authors report dependent-issue
latencies using a consumer and instruction stall control. IADD3 and IMAD are
analogues with a zero extra addend, LOP3 can express XOR, and SHF can express
a logical left shift with a zero fill operand. The table reports these native
instruction classes. OpenSM uses its own encodings and semantics. [Paper](https://arxiv.org/abs/1903.07486)

| OpenSM operation | Hardware analogue | OpenSM cycles | V100 cycles | T4 cycles | OpenSM minus either |
| --- | --- | ---: | ---: | ---: | ---: |
| ADD | IADD3 | 1 | 4 | 4 | -3 |
| XOR | LOP3 | 1 | 4 | 4 | -3 |
| SHL | SHF | 1 | 4 | 4 | -3 |
| MUL | IMAD | 3 | 5 | 5 | -2 |

The OpenSM issue gaps follow its configured execution delays and same-cycle
result visibility in the scheduler. The reference gaps describe native GPU
dependency timing. Their difference has no implication for throughput, elapsed
time, scheduler rankings, cache performance, or model accuracy. Eight simulator
lanes and 32 hardware lanes also make per-warp throughput comparisons
inappropriate. No latencies were fitted.

## Reproduce

Run from the source root with Python 3.10 or later. Use the path to the actual
executable on your platform. From the release archive use the executable in
`bin/`.

```sh
python scripts/compare_instruction_latency.py --exe build/opensm
```

The runner emits `results/m8/latency.json` and `latency.csv`. JSON includes
the launch configuration, binary hash, assembly hashes, and issue cycles.
CTest runs the same experiment and checks the OpenSM timing contract.

## External simulator follow-up

A matched Accel-Sim comparison remains pending. A candidate experiment would
take a pinned simulator revision and device configuration, capture a single
dependent warp on a supported GPU, and compare adjacent issue deltas using an
instrumented simulator trace. Validate the native instruction sequence first.
Record toolchain, trace and configuration hashes, clock domain, and any changes
to scheduling or pipeline parameters. Use distinct validation workloads if
parameters are fitted. This comparison needs a compatible toolchain and trace.
[Accel-Sim framework](https://github.com/accel-sim/accel-sim-framework)
