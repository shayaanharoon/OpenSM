# OpenSM 0.8.0 release candidate

Build and test in Release mode before generating a package. Run these commands
from the source root. For a single-configuration generator, the build type is
set at configure time. Visual Studio uses the explicit Release configuration.

```sh
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --config Release --parallel
ctest --test-dir build-release -C Release --output-on-failure --no-tests=error
cpack --config build-release/CPackConfig.cmake -C Release -B build-release/packages
```

The runtime component bundles the executable, license notices, launch configs,
examples, research inputs, scripts, and documentation. The archive is
platform-specific. On Windows the executable can require the matching Microsoft
Visual C++ runtime. Python is needed for experiments. Matplotlib is needed for
the scheduling plots.

Extract the ZIP and run from its root. On Windows, use `bin/opensm.exe`.

```sh
bin/opensm --version
bin/opensm run examples/sum.osm --config configs/minimal.json
python scripts/compare_instruction_latency.py --exe bin/opensm
```

The sum returns 42 in each lane. The timing script verifies every lane's result
and the default dependency intervals. Record the compiler and platform, test
summary, Git revision, and ZIP SHA-256 when preparing release artifacts.
Linux CI with sanitizers remains part of the release evidence. The local
package can be verified without publishing a tag, binary, or GitHub release.
