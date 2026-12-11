# Container benchmark baseline

[English](README.md) | [简体中文](README.zh-CN.md)

[Benchmark index](../README.md) · [Allocator benchmark publication](../allocator/README.md)

## Executive summary

This baseline compares four C++20 container implementations in one Release
executable. Small inline workloads avoid heap allocation and show a large
end-to-end advantage over this project's heap-only Vector. The advantage
depends on the operation. Repeated copy assignment into a warmed target favors
the capacity-reusing implementations, and the four containers have similar
sequential access throughput in the tested 4,096-element case.

The measurements date to December 4, 2026 and cover **844 cases with five
repetitions each**. Another **56 cases with five repetitions each** were
rechecked separately. The container and test sources are identified by
`smallvector-baseline` at `97f239db7d91329cbe602bdc31d03d6656dd28b4`. The
benchmark worktree at measurement time is identified by its source manifest.
The publication checked the data against the raw JSON without resampling
the complete suite. See the [data and provenance index](data/README.md).

## Test environment

| Setting | Recorded value |
| --- | --- |
| CPU and affinity | Intel Core i9-14900HX, pinned to P-core logical CPU 6, SMT sibling 7 |
| OS | Arch Linux, kernel 6.18.64-1-lts, x86-64 |
| Toolchain | GCC 16.2.1 and libstdc++ 16, C++20, `-O3 -DNDEBUG` |
| Benchmark libraries | Google Benchmark 1.9.4, LLVM 23.1.5 |
| Cache and power | Selected core has 48 KiB L1D and 2 MiB L2, shared 36 MiB L3, `powersave` governor |

The formal timing build used the default Release optimization flags without
Sanitizer instrumentation, LTO or `-march=native`. The linked LLVM binary
can have a different compilation configuration. Full CMake settings, CPU
topology and command details are in the [environment record](data/environment.txt).

## Compared containers

| Implementation | Storage and assignment behavior relevant to these tests |
| --- | --- |
| `std::vector` (libstdc++) | Heap storage. Copy assignment can reuse sufficient target capacity. |
| `mycppcontainer::Vector` | Heap storage with `std::allocator<T>`. Copy assignment prepares an independent copy and transfers ownership. |
| `mycppcontainer::SmallVector` | Inline slots with heap overflow. Copies up to the inline limit go inline. Copy assignment stages a separate copy. An occupied inline target can require staging an incoming inline move to protect an indirectly owned source. |
| `llvm::SmallVector` | Inline slots with heap overflow. May reuse target storage and capacity, including for a small value in a heap-backed target. Full exception safety is outside the scope of LLVM SmallVector. |

Baseline SBO comparisons use `N=8` unless indicated. A copy assignment can
produce different capacities and storage modes in the two SmallVectors.
These are differences in the work and contracts being compared. See the
[local SmallVector implementation](../../../include/mycppcontainer/small_vector.hpp)
and the [LLVM SmallVector header](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/ADT/SmallVector.h).

## Experimental methodology

The same templated fixtures generate and validate inputs for each applicable
implementation. End-to-end append includes construction, growth and
destruction. Isolated growth and copy or move use batches of 16 independent
fixtures, with preparation and final teardown outside the timed interval.
Assignment includes its internal work on the previous target. Repeated copy
assignment primes the target once and then repeatedly assigns the same source.
Read fixtures use equal values and a fixed permutation for random access.
[Timing scopes and fixture details](methodology.md).

CPU medians are computed from five random-interleaved repetitions after warmup.
The figures show the median with bars of ± one sample standard deviation.
Open diamonds mark CV greater than 10%. These bars describe measured
dispersion. Each batch time is divided by its operation count once.
Sequential and random scans use ns/element, and density scans use ns/object.
Line charts give each sampled size equal horizontal spacing.
CSV speedups use `baseline time / candidate time` within matched groups.
A value above one favors the candidate. Rechecks remain in a separate file.
[Verified summary](data/benchmark_summary.csv).

## SBO, reserve and growth

![Natural int append across the inline boundary](figures/a-small-append.svg)

Appending four `int` values took **4.96 ns** end to end for MyCppContainer
SmallVector and **25.98 ns** for its Vector, a **5.24×** speedup for this
workload. LLVM took **3.95 ns**. The local SmallVector rose from **7.04 ns** at
eight elements to **14.3 ns** at nine. These are total append workloads with
different element counts. The isolated growth experiment below controls the
starting storage state.

![Natural growth versus pre-reserved append](figures/b-reserve.svg)

Appending 64 `int` values to Vector took **70.58 ns** with natural growth and
**30.73 ns** after one reserve, or about **43.5%** of the original time. With
reserve included at that size, this project's SmallVector took **40.88 ns**
and `std::vector` took **31.07 ns**. Storage and capacity policies help
explain what each workload entails. The observed natural capacities start
`8 → 16 → 32` for the local SBO container and `8 → 17 → 35` for LLVM on
this machine. Some LLVM natural-append cases had higher variation, including
the 128-element case with a 24.1% formal CV and 12.4% on recheck.
[Capacity observations](data/capacity_growth.csv) and [rechecks](data/recheck_summary.csv).

![Isolated inline-to-heap overflow across capacities](figures/c-inline-overflow.svg)

Each point is one timed append from a full inline container. The fixture and
timer leave residual overhead. The shape over these sampled sizes establishes
neither an asymptotic complexity nor how much time a single relocation took.

## Copy and move

![Repeated assignment for three element types](figures/d-copy-assignment.svg)

For repeated copy assignment of 64 `int` values, medians were **2.94 ns**
(`std::vector`), **10.13 ns** (Vector), **12.06 ns** (SmallVector) and
**3.20 ns** (LLVM). For 64 elements of the 64-byte trivial value, the two SBO
containers took **56.52 ns** and **25.91 ns**, respectively. The capacity-reuse
paths can operate on an existing target buffer. The local containers first
construct a separate copy. With long strings the element's own allocation
may contribute as well. These measurements do not isolate those costs.

![Move construction and assignment by initial storage modes](figures/e-moves.svg)

The four-`int` move assignment into a nonempty inline target was **22.9 ns**
for local SmallVector and **20.5 ns** for LLVM. The longer recheck gave
**23.6 ns** and **20.5 ns**. The local container stages the input while
existing target elements are still alive. This prevents target destruction
from invalidating an indirectly owned source. Moving from a heap source
uses an ownership handoff. The figure measures ordinary `int` fixtures.

## Non-trivial element append

![Natural and reserved short and long string append](figures/i-string-append.svg)

The element is `std::string` in both tests, with lengths 8 and 128.
The observed short string held its characters inside the string object.
The container's SBO controls storage for string objects. String SSO controls
storage for a string's characters. At 64 short strings, the natural append
medians for MyCppContainer Vector and `std::vector` were **428.54 ns** and
**208.16 ns**. With pre-reserve they were **282.96 ns** and **101.93 ns**.
The gap that remains with reserve makes non-growing append code a candidate
for separate profiling. The suite also covers move-only pointee ownership
without treating pointee allocations as container allocations.
[String layout observation](data/string_layout.csv).

## Sequential and random access

![Sequential and shuffled access in nanoseconds per element](figures/f-access.svg)

For 4,096 `uint64_t` values, sequential `operator[]` medians were about
**0.098–0.100 ns/element** across all four implementations. At that size the
shuffled-index medians were about **0.197–0.202 ns/element**. These are
throughput results from repeated traversals that sum their inputs. Index
preparation is outside the timed loop.

## Object layout and cache behavior

![Container object sizes and inline capacity](figures/g-object-size.svg)

For `int` with `N=8` where applicable, container sizes were **24 B**, **24 B**,
**56 B** and **48 B** for `std::vector`, Vector, local SmallVector and
LLVM SmallVector, respectively. The local SBO container uses `size_t`
metadata. LLVM uses 32-bit size and capacity for the plotted types on
this platform. `sizeof` includes inline storage and any padding.
[Full layout table](data/object_layout.csv).

![Fixed-count and fixed-budget scans of small containers](figures/h-density.svg)

Traversing 4,096 containers with four values each took **1.17 ns/object**
for Vector and **1.26 ns/object** for SmallVector. With an approximately
1 MiB container-object array, the corresponding results were **1.23** and
**1.22 ns/object**. The second experiment equalizes the size of the object
array and changes how many objects fit. External heap storage is outside
the budget. Inline storage can avoid indirection and change object density
at the same time. The `N` sweep varies both effects and is insufficient
to attribute a difference to cache misses alone.

## Operation counts

The non-trivial Probe records element-level operations in a separate,
untimed experiment. For four input elements and two live target elements:

| Assignment scenario | MyCppContainer SmallVector | LLVM SmallVector |
| --- | --- | --- |
| Inline → nonempty Inline | 8 move constructions | 2 move constructions, 2 move assignments |
| Inline → Heap | 4 move constructions, resulting inline target | 2 move constructions, 2 move assignments, retained heap target |

At the first overflow with eight live elements, the local implementation
copies the eight Probe values when their move constructor is potentially
throwing and copying is available. The nonthrowing move variant moves all
eight. These counts substantiate the selected source paths. They do not
predict the instruction counts of an `int` benchmark.
[Count table with storage modes](data/operation_counts.csv).

## Assembly and hardware counters

The Release `uint64_t` summation probe shows SIMD in both SmallVector
subscript and raw-data loops. The subscript entry retains a storage comparison
before its loop, and the hot loop has no separate `std::launder` call. The
local append probes include inlined SIMD relocation loops. The LLVM POD path
calls its linked `grow_pod` implementation, which includes allocation,
`realloc` and copy branches. This identifies available code paths.
[Disassembly and symbols](data/assembly_notes.md).

All 18 `perf stat` event groups ran on the core PMU. The counts are
process-wide and include startup, calibration, framework and fixture work.
They do not have a denominator suitable for target-operation cycles/op.
The stable assembly probes need not match every registered hot loop.
[Perf commands and counters](data/perf_results.txt).

## Limitations and verification

Fifty-four formal cases exceeded 10% CV, and four reserve no-op cases fell
below 1 ns/op. The latter have blank speedup fields. Longer samples are
available for selected results. The single-machine benchmark used warmed
data, a frequency-scaling governor, and an enabled SMT sibling. Capacity
and pointer observations give inferred heap-growth or acquisition events.
The run did not intercept all underlying allocation and deallocation APIs.

The measurement round passed **206/206** tests in Debug, Release, and
ASan/UBSan with leak detection. The instrumented benchmark passed fixture
validation and the 50-case smoke. The earlier warning-enabled Release
correctness build emitted two `-Warray-bounds` diagnostics through
`SmallVector<NoDefault, 3>`. Their cause remains open. For publication,
the Debug suite and a four-container Release smoke were rerun.
[Correctness record](data/correctness.txt).

## Deferred experiments

Future controls could separate bulk relocation from growth policy,
allocator work from element storage, and compact metadata from cache
density. Other candidates include copy-assignment capacity reuse,
non-trivial append code generation, operation-scoped hardware counters,
and investigation of the Release warnings. These optimization experiments
are deferred while the project moves to Pool Allocator.

## Reproduction

Use a C++20 compiler, CMake, Ninja, LLVM development headers and a CMake
package for LLVM, and Google Benchmark 1.9 or later. The optional
`--fetch-benchmark` flag permits CMake to download the pinned v1.9.4 archive.
For offline use, pass a matching archive with `--benchmark-archive PATH`.
The runner can use `--llvm-dir` and `--benchmark-dir` for custom installations.
Run the commands from the repository root. Python scripts also accept paths
relative to the calling directory.

### Replay the Published Data

The public inputs in `data/` preserve the redacted per-repetition JSON. The
original ZIP remains in the local measurement record. Rebuild the summaries
and package a temporary copy of the public inputs:

```sh
data=docs/benchmarks/container/data
results=$(mktemp -d)
cp -R "$data"/. "$results/"
cp docs/benchmarks/container/methodology.md "$results/"
python3 benchmarks/container/scripts/summarize.py "$results" --archive
python3 benchmarks/container/scripts/verify_results.py "$results"
diff --strip-trailing-cr "$results/benchmark_summary.csv" "$data/benchmark_summary.csv"
diff --strip-trailing-cr "$results/recheck_summary.csv" "$data/recheck_summary.csv"
(cd "$results" && sha256sum -c mycppcontainer-baseline-results.zip.sha256)
```

[Recorded inputs and measured source verification](data/README.md) ·
[Benchmark build guide](../../../benchmarks/container/README.md) · [Methodology](methodology.md)

### Rerun and Redraw

```sh
python3 benchmarks/container/scripts/run_baseline.py --fetch-benchmark \
  --result-dir benchmarks/container/results/baseline-repeat

python3 benchmarks/container/scripts/verify_results.py benchmarks/container/results/baseline-repeat
```

The runner configures and builds Release, validates fixtures, runs a smoke
across all four containers, and writes JSON and CSV. It defaults to five
repetitions. Add `--filter '^B/append_all/.*int/N[08]/n9/none'` for a focused run, `--cpu N` for an allowed logical CPU, or `--no-perf`
if the machine lacks usable counters. Use a fresh output directory.
The figure suite expects the full set of plotted cases.

To regenerate the SVGs from the published data:

```sh
python3 -m venv build/benchmark-plot-venv
build/benchmark-plot-venv/bin/python -m pip install 'matplotlib==3.10.8'
build/benchmark-plot-venv/bin/python benchmarks/container/scripts/plot_results.py \
  --input-dir docs/benchmarks/container/data \
  --output-dir benchmarks/container/results/figures
```

Use `--input-dir benchmarks/container/results/baseline-repeat` to plot a new complete
run. [Benchmark build options](../../../benchmarks/CMakeLists.txt) ·
[Runner](../../../benchmarks/container/scripts/run_baseline.py) ·
[Plot script](../../../benchmarks/container/scripts/plot_results.py).
