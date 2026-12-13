# OpenSM

OpenSM is an open-source, configurable cycle-level SIMT GPU architecture simulator project. Its goal is to make scheduling, execution, and memory trade-offs measurable on a small architecture with explicit timing rules and reproducible experiments. The model is an independent research architecture with a custom assembly ISA. Hardware fidelity and CUDA binary compatibility are outside its scope.

## Status

M8 compares dependent instruction issue intervals against published GPU measurements and adds release packaging. M7 adds ten verified workloads, five-policy scheduling sweeps, and JSON/CSV metrics. M6 adds deterministic block dispatch across multiple SMs, private L1 caches, and contention for shared L2 and DRAM. Each SM has one resident block at a time. The scheduled SM also supports M4 masked divergence, nested reconvergence, and block-wide barriers. The M2 serial timing baseline remains available alongside M3. The independent M1 functional reference executes integer instructions, uniform branches, and flat global memory.

## Architecture

```mermaid
flowchart LR
    A["Assembly parser"] --> P["Decoded program"]
    P --> F["Functional reference"]
    P --> T["Cycle engine"]
    T --> M["Timed global and shared memory"]
    T --> S["Counters and traces"]
```

The decoded program is the shared input to both execution models. Their execution state and semantic checks are independent so differential tests can detect mismatches. See the [architecture specification](docs/architecture/overview.md) and the [M2 SM datapath and cycle contract](docs/design/timing-and-scheduling.md).

## Build and test

Use CMake 3.22 or newer and a C++20 compiler. CMake fetches pinned source releases for the JSON parser and, when `BUILD_TESTING` is enabled, GoogleTest. On Linux or WSL2, install a compiler and CMake through your distribution. For native Windows, install Visual Studio with **Desktop development with C++** and use its CMake or one on your PATH.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure --no-tests=error
```

On Linux or WSL2, run `./build/opensm run examples/sum.osm --config configs/minimal.json`. With the default Visual Studio generator on Windows, run `.\build\Debug\opensm.exe run examples/sum.osm --config configs/minimal.json` in PowerShell. The example executes four warp instructions and prints `r0 = 42` for each of eight lanes. `--help` lists all CLI options.

For cycle timing, run `./build/opensm simulate examples/timed_multiply.osm --trace` on Linux or WSL2. With the Visual Studio generator, run `.\build\Debug\opensm.exe simulate examples/timed_multiply.osm --trace`. The default run processes seven cycles. Add `--config configs/timed.json` to use four-cycle multiplication and compare the resulting eight-cycle run.

Run `opensm simulate examples/timed_multiply.osm --config configs/multiwarp.json --trace` using the built executable to see two warps compete for the shared multiplier. The trace identifies the warp on each issue and retirement event. Change `timing.scheduler` to compare the five policies.

For nested divergence, run `opensm simulate examples/divergence.osm --config configs/divergence.json --trace`.

For timed global and shared memory, run `opensm simulate examples/memory_roundtrip.osm --config configs/memory.json`. See the [memory design](docs/design/memory-and-counters.md) for timing and counters.

For M6 block placement, run `opensm simulate examples/grid_dispatch.osm --config configs/grid.json --trace`. The three blocks complete in five device cycles on two SMs.

See the [M7 reproduction guide](docs/research/methodology.md) for the workload suite, run commands, and plots.

See the [ISA specification](docs/isa/specification.md) for assembly syntax, the [functional reference design](docs/design/functional-reference.md) for the configuration and execution contract, and [contributing](CONTRIBUTING.md) for offline builds, clang-format, clang-tidy, and sanitizers.

## Research results and release

The adaptive scheduler tied round-robin in all 30 workload/profile pairs. Greedy-then-oldest and two-level scheduling each reduced cycles on 21 pairs. The [M7 methodology](docs/research/methodology.md) gives the full comparison.

The M8 study measures OpenSM default dependent-issue gaps of one cycle for ADD, XOR, and SHL and three cycles for MUL. The published V100 and T4 analogues take four and five cycles respectively. See the [research report](docs/research/report.md) for the opcode mappings, limitations, and reproduction steps. The [release guide](docs/research/release.md) covers the local package and release checks.

OpenSM currently supports up to eight lanes per warp, one resident block per SM, and integer operations. Hardware throughput, memory timing, and end-to-end cycle counts have no external calibration.

## Repository organization

| Path | Responsibility |
| --- | --- |
| `include/opensm/`, `src/` | Public interfaces, implementations, and CLI |
| `configs/` | Minimal launch, serial and multi-warp timing profiles, and planned research baseline |
| `examples/` | Runnable assembly examples |
| `tests/` | Unit, integration, and regression tests |
| `benchmarks/`, `experiments/` | Workloads and experiment definitions |
| `scripts/`, `tools/`, `results/` | Automation, utilities, and local run outputs |
| `docs/` | Requirements, specifications, validation, methodology, and decisions |
| `cmake/`, `.github/workflows/` | Build settings and CI |

See the [roadmap](ROADMAP.md) for milestone exit criteria and the [validation plan](docs/validation/plan.md) for the evidence required before reporting cycle counts or research results.

## License and references

OpenSM is distributed under the [MIT License](LICENSE).

- Bakhoda et al., *Analyzing CUDA Workloads Using a Detailed GPU Simulator*, ISPASS 2009. [Publication](https://www.microsoft.com/en-us/research/publication/analyzing-cuda-workloads-using-detailed-gpu-simulator/)
- Khairy et al., *Accel-Sim: An Extensible Simulation Framework for Validated GPU Modeling*, ISCA 2020. [Paper](https://par.nsf.gov/servlets/purl/10302226)
- Rogers, O’Connor, and Aamodt, *Cache-Conscious Wavefront Scheduling*, MICRO 2012. [Publication](https://engineering.purdue.edu/tgrogers/publication/rogers-micro-2012/)
- Narasiman et al., *Improving GPU Performance via Large Warps and Two-Level Warp Scheduling*, MICRO 2011. [Publication](https://istc-cc.cmu.edu/publications/papers/2011/improving-GPU_abs.shtml)
