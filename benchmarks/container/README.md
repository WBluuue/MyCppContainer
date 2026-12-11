# Container benchmark source

This suite compares `std::vector`, the two local vectors, and LLVM SmallVector.
It requires a working LLVM CMake package and a C compiler for LLVM's dependency
probes. See the [common dependency options](../README.md).
[Study and results](../../docs/benchmarks/container/README.md)

From the repository root:

```sh
cmake -S . -B build/container-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DMYCPPCONTAINER_ENABLE_BENCHMARKS=ON
cmake --build build/container-release --target container_lab_benchmarks --parallel 2
build/container-release/benchmarks/container/container_lab_benchmarks --benchmark_list_tests
build/container-release/benchmarks/container/container_lab_benchmarks --benchmark_dry_run
```

The [Runner](scripts/run_baseline.py) configures and builds its own executable,
validates fixtures, runs timings, and packages summaries. It defaults to
`benchmarks/container/results/baseline/` and requires an unused output
directory. The [analysis and packaging script](scripts/summarize.py) can also
replay existing data. The [plot script](scripts/plot_results.py) reads the
published summaries by default and writes SVGs under `results/figures/`.
[Reproduction commands](../../docs/benchmarks/container/README.md#reproduction)
