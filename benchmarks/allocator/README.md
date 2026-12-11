# Allocator study

This target measures the allocator implementations identified by `allocator-baseline`.
Configure the allocator target separately from the earlier LLVM container suite.
[Published report and measurements](../../docs/benchmarks/allocator/README.md)

```sh
cmake -S . -B build/allocator-study/release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

cmake --build build/allocator-study/release --parallel 3
build/allocator-study/release/benchmarks/allocator/allocator_diagnostics --validate
build/allocator-study/release/benchmarks/allocator/allocator_benchmarks --benchmark_dry_run
```

Use an installed Google Benchmark 1.9+ or the existing CMake options
`MYCPPCONTAINER_FETCH_BENCHMARK` and `MYCPPCONTAINER_BENCHMARK_ARCHIVE` to use the
pinned 1.9.4 archive. The allocator target does not link LLVM. For fixture validation,
enable `MYCPPCONTAINER_BENCHMARK_SANITIZERS` in a separate Debug build. The
`MYCPPCONTAINER_ENABLE_SANITIZERS` switch instruments the CTest target independently.

Choose an allowed CPU from your machine's affinity mask. CPU 2 was verified
as a P-core on the recorded host. Run the commands in order with a fresh result
directory. The Python environment used for the last command needs Matplotlib.

```sh
results=build/allocator-study/MyCppContainer-Allocator-Benchmark-Results
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 --repeat 5 --min-time 0.02 formal
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 diagnostics
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 --repeat 5 --min-time 0.02 recheck
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

## Measurement boundaries

The runner records every case and subprocess in the output directory. Each
formal sample is one Google Benchmark process reporting a run mean. A fixed
seed shuffles the case order separately for each of five repetitions. Each
successful JSON result is checkpointed. A result directory binds the formal
settings and executable checksum. Resume with those same settings. The
isolated C++ diagnostic executable prints CSV or an operation count.

| Group | Timed work |
| --- | --- |
| F | Immediate and batch cases time allocation and per-Block return from a prepared pool. Churn times a release/replacement pair with a fixed live population. Warm allocation excludes return. Fresh allocation starts from a newly constructed allocator; the Fixed case pre-reserves enough Blocks outside timing. Reserve and Grow use the same Growable policy in the paired sweep. Bulk release times a single whole-batch reclamation. |
| O | Each operation creates and destroys the same object type or replaces one live object. The implementation writes and observes the object in all arms. Nontrivial objects have a local constructor and observable destructor with zero internal heap allocations. |
| C | The metadata-only append case prepares the first `n-1` descriptors outside timing and appends the nth. The vector variants store a moveable proxy with PoolChunk's size and alignment. Intrusive metadata includes heap allocation of one node per descriptor. Traversal sums initialized descriptor values. End-to-end variants share 64-byte Blocks, 16-byte alignment, an intrusive Block free list and the same Bump Pointer logic. Intrusive ownership packs its header and Block storage into one upstream request. Density visits multiple already-warmed pool objects in a shuffled order. |
| A | Allocation-only builds the pointer table in advance and excludes reclamation. The supplied monotonic buffer is allocated and initialized outside allocation-only timing and inside full-lifetime timing. Full lifetime times construction, allocation, one byte write per request and reclamation. Recurring cycles and isolated reclamation are separate case families. |
| D | Allocation-only uses the same experimental implementation with one policy parameter changed. Growth cases keep every request within the initial Slab size, so fixed and doubling variants receive ordinary requests throughout. Runtime alignment comes from the input vector. Constant alignment inserts a literal at the allocation call site, and assembly probes independently verify compilation of the arithmetic. |
| P | The four primary arms use Growable FixedBlockPool and differ only in advance reservation and page-touch forwarding. Reservation-only, first allocation, byte and full-Block first writes, refill, warmed reuse, sequential and random access, churn and release use separate boundaries. Full lifecycle includes reservation when selected, allocation with one byte write per Block and release. Construction of the empty pool handle and pointer tables are outside P timing. |

The two PMR Arena modes use libstdc++'s growing monotonic resource with the
initial-size constructor or a caller-owned initial buffer. A fresh allocator
may receive reused pages from the heap. The mmap phase diagnostic uses a new
anonymous mapping in both arms and has its own data series. The volatile
Pre-touch loop writes one byte on every page intersecting the allocation,
including a leading or trailing partial page.

## Counters and statistics

`ops_per_batch` defines normalization. For example, a batch comparing per-Block
return uses one operation per Block, while the isolated release case uses one
operation for the entire release. The processed files keep both the original
batch time and normalized CPU and wall time. Area under the RSS curve, live
payload, held upstream bytes and cumulative bytes have separate meanings.

The CountingMemoryResource runs independently from Google Benchmark timing.
Metadata allocated through `std::allocator` lies outside the PMR counters.
The layout diagnostic models descriptor heap bytes from capacity and descriptor
size. Arena memory snapshots reconstruct ordinary and Large Slab paths from
the request stream and verify each refill against the upstream trace.

Latency samples use `steady_clock` at the boundary of a single operation.
They retain timer overhead and are reported separately from repeat averages.
Growth and page-touch samples are sampled conditionally in a constructed
state. The clock-only samples give an overhead reference. perf uses fixed
loop counts and records the whole process, including preparation and teardown.
Assembly output identifies the actual noinline probe symbols in the Release
executable. The probes leave the official allocator implementation untouched.

## Focused runs

Pass a Python regular expression to `--filter` for a focused formal or
recheck run. Case IDs retain their positions in the full catalog. Use a fresh
output directory for a different filter and the same arguments to resume.

```sh
CPU=2  # replace with an allowed CPU
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output benchmarks/allocator/results/smoke --cpu "$CPU" --repeat 1 --min-time 0.002 \
  --filter '^F/batch/grow/64/16/256/4096/lifo$' formal
```

Relative paths are resolved from the caller's directory. The
[reproduction guide](../../docs/benchmarks/allocator/README.md#reproduction) covers
published-data analysis, plotting, and the full-study packager.
