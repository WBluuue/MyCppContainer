# Benchmark source and tools

Enable either suite or both in one build tree. The common CMake entry
resolves Google Benchmark once. Each suite keeps its own fixtures and tools.

| Suite | CMake option | Target | Guide |
| --- | --- | --- | --- |
| Container | `MYCPPCONTAINER_ENABLE_BENCHMARKS` | `container_lab_benchmarks` | [Build and run](container/README.md) |
| Allocator | `MYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS` | `allocator_benchmarks`, `allocator_diagnostics` | [Build and run](allocator/README.md) |

CMake first looks for Google Benchmark 1.9+. Use
`-DMYCPPCONTAINER_FETCH_BENCHMARK=ON` to use the pinned 1.9.4 release,
optionally with `-DMYCPPCONTAINER_BENCHMARK_ARCHIVE=/path/to/benchmark-v1.9.4.tar.gz`
for a local copy. Both suites default off.

Scripts locate the repository from their own location. Relative CLI paths
are resolved from the caller's directory.
Use a fresh directory under a suite's ignored `results/` or under `build/`
for new output. [Published studies and data](../docs/benchmarks/README.md)
