# Reproduce the allocator study

Use this repository's published benchmark source. The original measurement
used `5f4ddbb07d6c2cb223df1965cec04d8276e38b34` with the benchmark worktree
applied. The [measurement hashes](data/measured-source.sha256) identify the
exact original inputs. Publication formatted the benchmark CMake block and
made the analyzer create its output directory when reading an extracted
archive. Core source and correctness tests match the measured baseline.

## Analyze the published data

Run from the repository root. Use an unused directory and Python 3. Add
`--plots` when Matplotlib is available. The analysis reads the manifest, each
raw process JSON, and the standalone diagnostic files. It writes tables to
`processed/` and figures to `figures/` under the output directory.

```sh
data=docs/benchmarks/allocator/data
(cd "$data" && sha256sum -c raw-evidence.zip.sha256)
results=build/allocator-analysis
mkdir -p "$results"
unzip -n "$data/raw-evidence.zip" -d "$results"
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
diff --strip-trailing-cr "$results/processed/summary.csv" "$data/summary.csv"
diff --strip-trailing-cr "$results/processed/tail_latency.csv" "$data/tail_latency.csv"
```

## Build and rerun

Set `CPU` to an allowed CPU from `taskset -pc $$`. On supported Intel hybrid
Linux hosts, `/sys/bus/event_source/devices/cpu_core/cpus` lists P-cores.
The recorded system used CPU 2 with CPU 3 as its SMT sibling.
Run the formal, diagnostic, and recheck phases serially.

```sh
cmake -S . -B build/allocator-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON
cmake --build build/allocator-release --parallel
build/allocator-release/benchmarks/allocator/allocator_diagnostics --validate
build/allocator-release/benchmarks/allocator/allocator_benchmarks --benchmark_dry_run

results=build/allocator-repeat
CPU=2
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" --repeat 5 --min-time 0.02 formal
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" diagnostics
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" --repeat 5 --min-time 0.02 recheck
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

The allocator targets require Google Benchmark 1.9+ and use Linux process and
page diagnostics. Pass `-DMYCPPCONTAINER_FETCH_BENCHMARK=ON` to fetch the
pinned 1.9.4 release. A local copy can be selected with
`-DMYCPPCONTAINER_BENCHMARK_ARCHIVE=/path/to/benchmark-v1.9.4.tar.gz`.
LLVM is used by the separate container benchmark.

The runner binds result directories to the formal settings and the executable
checksum. Use the same settings to resume. Use a fresh directory when the
build, CPU, or formal configuration changes. The recheck phase selects
high-variation cases from the regenerated summary and keeps the recorded
decision pairs. It measures at 0.08 s minimum per run. The `--min-time 0.02`
argument to recheck identifies the original formal configuration.

`taskset`, `perf`, `nm`, and `objdump` enable the profiling and disassembly
diagnostics. The archive includes the original command log, named probe
outputs, and per-case operation counts under `execution/` and `raw/`.
The supplemental [packager](../../../benchmarks/allocator/scripts/package_allocators.py)
collects a complete local study handoff from its result directory and sibling
`preflight/`, `logs/`, and `release/` directories. It verifies the measured
executable, Git identity, source hashes, and complete formal and recheck
inputs. Use the study's original checkout and preflight to package an
existing historical run. The analysis command
above works directly from the published archive.
[Build and benchmark setup](../../../benchmarks/allocator/README.md)
