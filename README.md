# OpenSM

OpenSM is an open-source, configurable cycle-level SIMT GPU architecture simulator project. Its goal is to make scheduling, execution, and memory trade-offs measurable on a small architecture with explicit timing rules and reproducible experiments. The model is an independent research architecture with a custom assembly ISA. Hardware fidelity and CUDA binary compatibility are outside its scope.

## Status

M0 provides a C++20 build, a minimal CLI, four CLI smoke tests, CI configuration, and architectural specifications. It does not yet execute instructions, advance simulated cycles, or read JSON configurations. Benchmark results will appear after the workloads and counters are implemented and validated.

## Planned architecture

```mermaid
flowchart LR
    A["Assembly parser"] --> P["Decoded program"]
    P --> F["Functional reference"]
    P --> T["Cycle engine"]
    T --> M["Memory hierarchy"]
    T --> S["Counters and traces"]
```

The decoded program is the shared input to both execution models. Their execution state and semantic checks are independent so differential tests can detect mismatches. See the [architecture specification](docs/architecture/overview.md).

## Build and test

Use CMake 3.22 or newer and a C++20 compiler. On Linux or WSL2, install a compiler and CMake through your distribution. For native Windows, install Visual Studio with **Desktop development with C++** and use its CMake or one on your PATH.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --config Debug --parallel
ctest --test-dir build -C Debug --output-on-failure --no-tests=error
```

For a quick start on Linux or WSL2, run `./build/opensm --version`. With the default Visual Studio generator on Windows, run `.\build\Debug\opensm.exe --version` in PowerShell. Either prints `OpenSM 0.0.1`. Replace `--version` with `--help` to see the available options. See [contributing](CONTRIBUTING.md) for clang-format, clang-tidy, and sanitizer commands.

## Repository organization

| Path | Responsibility |
| --- | --- |
| `include/opensm/`, `src/` | Public interfaces, implementations, and CLI |
| `configs/` | Draft minimal and baseline JSON configurations |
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
