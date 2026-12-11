# Allocator Benchmark

[English](README.md) | [简体中文](README.zh-CN.md)

[Benchmark index](../README.md) · [Methodology](methodology.md) ·
[Data and provenance](data/README.md) · [Figure index](figures/README.md)

## Executive Summary

This single-threaded study compares fixed-block reuse, typed object lifetime management, Chunk ownership, and Arena
allocation policies. It contains **352 formal cases with 1,760 independent process runs**, **23 rechecked cases with
115 runs**, and **292,000 single-operation latency samples**. All **1,875** Google Benchmark run records are retained.
[Case manifest](data/MANIFEST.csv)

| Case family | Formal cases |
| --- | ---: |
| FixedBlockPool | 81 |
| ObjectPool | 24 |
| Chunk Management | 75 |
| ArenaAllocator | 100 |
| Arena policy variants | 20 |
| Pre-touch | 52 |

- FixedBlockPool cut allocation/return cost against direct new/delete and PMR Pool in the 64 B LIFO batch. Random
  return increased the cost.
- The 64 B ObjectPool recheck remained close to manual lifetime management. Inline Chunk descriptors avoided early
  metadata allocations, while the end-to-end Pool results depended on the workload.
- The ordinary mixed-alignment Arena trace favored monotonic. Some 64 KiB mixed traces favored Arena. Growth and
  reclamation changed retained storage.
- Pre-touch moved page faults into preparation or refill. A faster first write could coincide with a slower complete
  lifecycle and a higher RSS.

## Test Environment

| Setting | Recorded value |
| --- | --- |
| CPU | Intel Core i9-14900HX, x86-64 |
| Affinity and SMT | Single-threaded, pinned with `taskset` to P-core logical CPU 2. CPU 3 shares the physical core |
| Cache on the selected core | 48 KiB L1D, 2 MiB L2, and 36 MiB shared L3 |
| OS and kernel | Arch Linux, Linux 6.18.64-1-lts |
| Compiler and standard library | GCC 16.2.1, C++20, libstdc++, glibc 2.44 |
| Benchmark and build | Google Benchmark 1.9.4, Release `-O3 -DNDEBUG -Wall -Wextra -Wpedantic` |
| Page size and THP | 4,096 B, `always` recorded for Transparent Huge Pages |
| Governor | `powersave` |
| Measured HEAD | `5f4ddbb07d6c2cb223df1965cec04d8276e38b34` plus the benchmark worktree |
| Correctness baseline | `allocator-baseline` at `7e57e86e19e1c033151b78bf51cd926a5f2a9ccf` |

The measured core headers and correctness tests match the tag. The source manifest identifies the files present in the
measurement worktree. [Recorded environment and compiler commands](data/environment.md) · [Measured source
hashes](data/measured-source.sha256)

## Compared Allocators

| API or control | Measured scope |
| --- | --- |
| FixedBlockPool | Fixed and Growable policies, individual Block return, reserve, and bulk reclamation |
| ObjectPool and manual FixedBlockPool | Identical object construction, observation, and destruction |
| Standard and PMR controls | Direct `operator new/delete`, PMR new/delete, and `std::pmr::unsynchronized_pool_resource` on comparable requests |
| Chunk ownership controls | `std::vector`, `SmallVector<…, 4>`, and an intrusive Chunk list |
| ArenaAllocator and PMR Arena | Ordinary and Large Slabs versus `std::pmr::monotonic_buffer_resource` with dynamic storage or a caller-provided buffer |
| Arena and page controls | Alignment arithmetic, request routing, fixed or geometric growth, Reset or Release, and four reserve/Pre-touch combinations |

## Experimental Methodology

A fixed seed determines access traces and shuffles case order separately for each of five repetitions. Each formal
sample is a process run mean. Reported CPU medians and min–max error bars summarize those five run means. Wall time,
iterations, throughput, sample standard deviation and CV remain in the CSVs. Formal and recheck minimum times were
0.02 s and 0.08 s. Fixed-count first-allocation and refill cases run 256 batches to bound untimed setup.
`ops_per_batch` sets the normalization denominator. Logical bytes describe request volume. Single-operation tail
samples have their own timing boundary. [Methodology](methodology.md) · [Summary](data/summary.csv) · [Per-run
data](data/all_cases.csv)

## FixedBlockPool

The prepared-pool comparisons use 64 B Blocks, 16 B alignment and 256 Blocks/Chunk. Immediate returns the
just-allocated Block. The batch has 4,096 Blocks with a precomputed return order. Churn replaces one checked-out Block
at a time with 4,096 Blocks live. The general allocators receive the same request sizes and return order in comparable
cases.

![Fixed-block reuse](figures/fixed-reuse.svg)

| Implementation | Immediate ns/pair | LIFO batch ns/pair | Churn ns/replace |
| --- | ---: | ---: | ---: |
| new/delete | 6.207 | 17.384 | 6.594 |
| PMR new/delete | 10.125 | 21.649 | 10.600 |
| PMR Pool | 14.746 | 14.132 | 31.453 |
| Fixed | 0.461 | 2.698 | 1.835 |
| Growable | 0.459 | 2.631 | 1.810 |

For the LIFO batch, the control-to-Growable time ratios were **6.61×** for new/delete and **5.37×** for PMR Pool. Its
Immediate recheck was **0.432 ns/pair**, an inlined batched mean. Returning the same address lets the compiler fold
some cancelling state changes. The noinline probe and single-operation timer have different measurement boundaries.
libc caches, address distributions and inlining all affect the relative general-allocator results.

![LIFO, FIFO and random Block return](figures/fixed-order.svg)

Growable LIFO, FIFO and random medians were **2.63**, **2.97** and **4.88 ns/pair**. Return order affects both the
return accesses and the next Free List layout. The experiment leaves the individual cache, TLB and pointer-dependency
costs unresolved.

![Reserve and Grow across Chunk sizes](figures/fixed-reserve.svg)

| Blocks/Chunk | Grow ns/alloc | After Reserve ns/alloc |
| ---: | ---: | ---: |
| 64 | 4.59 | 0.68 |
| 256 | 0.98 | 0.66 |
| 1,024 | 0.99 | 0.67 |
| 4,096 | 0.57 | 0.58 |

Both arms use Growable. This interval covers allocation and excludes setup and return. The 4,096-Block workload fits
one 4,096-Block Chunk and the difference there is within short-run variation. The standalone reserve cost is in the
data. Bulk Release uses time per whole batch so the different storage reclamation semantics remain visible.
[Fixed-block results and separate reserve setup](data/fixed_block_pool.csv)

## ObjectPool

The comparison uses the same T, alignment, initialization, observed writes, and destruction. It covers Immediate,
batch, random destruction, and Churn for ordinary 16/64/256 B shapes and a 64 B over-aligned shape. Nontrivial objects
do their work locally without additional heap allocations.

![Typed ObjectPool and manual object lifetime](figures/object.svg)

The formal 64 B Immediate medians were **6.97 ns/pair** for new/delete, **14.91** for PMR Pool, **1.204** for manual
FixedBlockPool and **1.171** for ObjectPool. Manual and ObjectPool rechecks were **1.203** and **1.197 ns/pair**.
Nontrivial Churn was about **3.39** and **3.22 ns/replace**. The noinline diagnostic measured **82.64** and **85.64
instructions/pair** as amortized process counts. This comparison found no decisive wrapper time penalty on the
measured hot paths. Constructor-failure rollback is covered by correctness tests with a separate scope. [Timing
CSV](data/object_pool.csv) · [ObjectPool probe](data/assembly/probe_object_create.txt) · [Manual
probe](data/assembly/probe_manual_create.txt)

## Chunk Management

The three reference pools use 64 B Blocks, 16 B alignment, the same Blocks/Chunk, Bump Pointer, and LIFO Free List.
The intrusive variant places header and payload in one PMR request. The contiguous variants own `PoolChunk`
descriptors. The metadata-only tests use size- and alignment- matched proxies. Linked node creation uses a heap
allocation per descriptor in the synthetic test. Traversal reads prebuilt descriptors.

![Pool object and metadata footprint](figures/chunk-density-layout.svg)

| Reference layout | Pool object B | Heap metadata at 4 Chunks B | At 5 Chunks B | Estimated allocations from 4 to 5 | Packed overhead per Chunk B |
| --- | ---: | ---: | ---: | --- | ---: |
| vector | 64 | 160 | 320 | 3→4 | 0 |
| SmallVector<…, 4> | 224 | 0 | 320 | 0→1 | 0 |
| intrusive | 48 | 0 | 0 | 0→0 | 32 |

SmallVector uses four inline descriptors and adds 160 B to the reference Pool object. Capacity changes model separate
descriptor allocations outside PMR. Intrusive overhead includes header and padding. A 1,024 B payload used a 1,056 B
request. Fourth/fifth proxy appends took about 275/279 ns. The timing boundary is of comparable cost, so the
allocation evidence comes from capacity and from the separate metadata phase that builds and destroys batches of 32
structures. [Boundary chart](figures/chunk-boundary.svg) · [Layout model](data/chunk_layout.csv) · [Metadata
lifecycle](data/metadata_phases.csv)

![Traversal of prebuilt descriptors](figures/chunk-traversal.svg)

| Reference layout | 64 Chunks fresh ns/alloc | 64 Chunks warm ns/pair | 1,024 descriptors ns/visit |
| --- | ---: | ---: | ---: |
| vector | 4.297 | 3.635 | 0.201 |
| SmallVector | 4.116 | 4.785 | 0.192 |
| intrusive | 5.143 | 3.718 | 0.958 |

Contiguous traversal took about one fifth of the linked-list time in this fixture. Normal allocator fast paths bypass
Chunk metadata, and the end-to-end differences were smaller. For 64 pools, vector/intrusive density CVs were about
27%/80% formal and 51%/61% on recheck. The data support no reliable density ranking. [End-to-end
chart](figures/chunk-end-to-end.svg) · [Chunk timings](data/chunk_management.csv)

## ArenaAllocator

### Allocation Performance

All arms consume the same request traces and pointer arrays. Allocation-only excludes reclamation. Full lifetime
includes construction, allocation, a one-byte first write per request, and reclamation. The supplied monotonic buffer
is prepared within the lifetime interval.

![Arena allocation by request trace](figures/arena-batches.svg)

| Trace | Batch | Arena ns/alloc | monotonic ns/alloc | new ns/alloc | PMR new ns/alloc |
| --- | ---: | ---: | ---: | ---: | ---: |
| Fixed 64 B | 4,096 | 2.50 | 1.94 | 27.18 | 18.93 |
| Mixed size and alignment | 4,096 | 3.95 | 1.86 | 76.72 | 39.51 |
| Marked 1% at 64 KiB | 256 | 10.42 | 12.78 | 37.93 | 17.76 |
| Marked 5% at 64 KiB | 256 | 14.70 | 27.95 | 75.38 | 42.46 |
| Marked 1% at 1 MiB | 256 | 20.59 | 15.20 | 43.56 | 32.24 |

The 5% row starts with a 4,096 B Slab and marks every 20th request starting at index 0. It contains 13 requests of 64
KiB and fills the rest with 64 B requests. The monotonic recheck median was **27.06 ns/alloc**, with CV falling from
about 27.7% to 3.5%. The ordinary mixed trace and the 1 MiB trace favor monotonic. Some 64 KiB mixed traces favor
Arena. Resource growth and upstream behavior are possible contributors. [Full Arena timings including the
supplied-buffer control](data/arena_allocator.csv)

### Alignment

Ownership, argument checks and capacity logic are shared across the experimental Modulo and Bit-mask variants.

![Runtime and constant alignment arithmetic](figures/arena-alignment.svg)

Runtime mixed alignment took **3.83/2.11 ns/alloc** for Modulo/Bit-mask. Constant alignment took **1.70/1.65
ns/alloc**. Runtime probes showed `div` and `and` respectively, and both constant-64 probes used `and`. [Arena
variants](data/arena_variants.csv) · [Assembly probes](data/assembly/)

### Growth Policy

![Fixed and geometric Slab growth](figures/arena-growth.svg)

The fixed request trace fits every request in the initial Slab, which isolates growth from Large allocation routing.
At 4,096 B initial and 512 requests, doubling/fixed took about **2.73/2.86 ns/alloc**, close to run variation. The
larger distinction is upstream calls and held bytes.

Large-first and Bump-first used the same allocation semantics. Their medians for fixed, 1% and 5% traces were
**2.63/2.59**, **13.40/12.74** and **24.33/24.92 ns/alloc**. The 5% recheck gave **24.62/25.24**. The ordering effect
was small for the last pair and changed direction across traces. A separate dynamic-threshold diagnostic with a 4,096
B initial Slab and 512 requests observed **5** and **24** actual Large requests in the traces marked 1% and 5%.
Routing depends on the threshold at each request. [Routing comparison](figures/arena-order.svg) ·
[Variants](data/arena_variants.csv) · [Threshold and upstream data](data/arena_memory.csv)

### Reset and Release

![Reset and Release by batch](figures/arena-reclaim.svg)

Batches of 16, 64, 256, and 4,096 requests of 64 B span the first Slab and multi-Slab regimes. The 16-request cycle
medians were **2.15** for Reset and **3.47 ns/alloc** for Release. At 4,096 requests they were **5.11** and **7.21
ns/alloc**. Isolated reclamation, also measured with Large requests, uses ns/batch. Reset preserves the first ordinary
Slab. Release returns all upstream storage held by the Arena. [Timing CSV](data/arena_allocator.csv)

## Pre-touch and Page Faults

All four arms use Growable FixedBlockPool and vary advance reserve and per-page writes. Formal timings use
`new_delete_resource`. Phase diagnostics also include a separate backend with fresh anonymous `mmap` regions. The 4
MiB full-working-set comparison uses 64 B Blocks and 1,024 Blocks/Chunk.

![Allocation, first write, and warm reuse](figures/pretouch-phases.svg)

| Strategy | Allocate ns/Block | Allocate + first write ns/Block | Warm ns/pair | Full lifecycle ms/batch |
| --- | ---: | ---: | ---: | ---: |
| Grow OFF | 1.32 | 8.52 | 0.735 | 0.599 |
| Grow ON | 7.77 | 9.28 | 0.765 | 0.650 |
| Reserve OFF | 0.67 | 8.77 | 0.729 | 0.652 |
| Reserve ON | 0.63 | 2.50 | 0.736 | 0.770 |

Standalone reserve setup took **0.038/0.508 ms** OFF/ON. When the pool grows, Pre-touch adds work to refill. With
Reserve, the first-write recheck fell from **8.60 to 2.62 ns/Block**, about **69.6%**. The formal full-lifecycle
median rose from **0.652 to 0.770 ms**, about **18.2%**. Warm results stayed close. [Formal and recheck
timings](data/pretouch.csv)

![Minor faults by mmap phase](figures/pretouch-faults.svg)

| Strategy | Reserve | Allocate | First write |
| --- | ---: | ---: | ---: |
| Grow OFF | 2 | 1 | 1,024 |
| Grow ON | 2 | 1,025 | 0 |
| Reserve OFF | 2 | 0 | 1,024 |
| Reserve ON | 1,026 | 0 | 0 |

These are minor-fault medians across five independent mmap processes. The ON variant wrote 1,024 bytes across 1,024
pages. Faults shifted from first write to reserve or allocation. Setup and phase sampling include process and boundary
effects. Major faults are also retained in the CSV. [Per-process diagnostics](data/pretouch_phase_runs.csv)

![RSS at partial and full utilization](figures/pretouch-rss.svg)

With 64 MiB reserved and about 10% used on the new/delete backend, post-first-write RSS medians were about **12.1/69.8
MiB** OFF/ON. Both arms held 64 MiB of upstream storage and about 6.4 MiB live payload. Formal lifecycle medians were
about **1.17/13.96 ms** at partial utilization and **15.15/17.90 ms** at 100%. OS page reclamation still applies, and
process history contributes to peak RSS. [Lifecycle chart](figures/pretouch-lifetime.svg) · [Phase
medians](data/pretouch_phases.csv)

## Memory Utilization

CountingMemoryResource tracks requests and frees plus cumulative, current and peak bytes. Utilization is live payload
divided by held upstream bytes at the same point. Metadata heap estimates and RSS use separate sources.
[FixedBlockPool stride, unused Blocks and reuse](data/pool_memory.csv)

![Live payload and held Arena storage](figures/memory-arena.svg)

In the 4,096 B initial, 512-request mixed-alignment Arena snapshot, held storage was **126,976 B**, live payload
**102,500 B**, padding **16,253 B**, older Slab tails **703 B**, and the current tail **7,520 B**. Reset retained
**4,096 B**. Release returned held bytes to zero.

![Upstream requests under two growth policies](figures/growth-memory.svg)

| Initial Slab B | Growth | Upstream calls for 8,192 requests | Held B | Unused B |
| ---: | --- | ---: | ---: | ---: |
| 1,024 | Doubling | 10 | 1,047,552 | 523,264 |
| 1,024 | Fixed | 512 | 524,288 | 0 |
| 4,096 | Doubling | 8 | 1,044,480 | 520,192 |
| 4,096 | Fixed | 128 | 524,288 | 0 |
| 16,384 | Doubling | 6 | 1,032,192 | 507,904 |
| 16,384 | Fixed | 32 | 524,288 | 0 |

With a 4 KiB initial Slab and 512 KiB payload, doubling held **1,020 KiB** (about **50.2%** utilization), and fixed
growth held **512 KiB**. This trace exactly fills the fixed Slabs and just crosses a doubling boundary. The
utilization difference varies with the working set. [Utilization](data/memory_utilization.csv) · [Arena
breakdown](data/arena_memory.csv) · [Growth snapshots](data/growth_memory.csv)

## Tail Latency

`steady_clock` measures one operation and its clock overhead. Growth samples start with a full Chunk or Slab.
First-write samples include allocation and a one-byte write. Arena Reset and Release start with equivalent ordinary
and Large Slab layouts.

![Single-operation timings and the clock baseline](figures/tail-latency.svg)

| Path | Samples | P50 ns | P95 ns | P99 ns | P99.9 ns | Max ns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Clock | 20,000 | 10 | 10 | 11 | 11 | 31 |
| FixedBlockPool Free List | 20,000 | 10 | 12 | 12 | 13 | 187 |
| FixedBlockPool Bump | 20,000 | 10 | 13 | 14 | 32 | 5,784 |
| Chunk growth, 64 Blocks, OFF | 20,000 | 20 | 21 | 24 | 34 | 557 |
| Chunk growth, 64 Blocks, ON | 20,000 | 23 | 27 | 28 | 34 | 568 |
| Chunk growth, 4,096 Blocks, OFF | 4,000 | 675 | 935 | 2,994 | 4,357 | 24,223 |
| Reserve first write OFF | 20,000 | 12 | 13 | 13 | 14 | 4,003 |
| Reserve first write ON | 20,000 | 11 | 14 | 16 | 37 | 6,411 |
| Arena fast path | 20,000 | 11 | 12 | 12 | 24 | 4,368 |
| Arena ordinary growth | 20,000 | 15 | 17 | 17 | 25 | 288 |
| Arena Large | 20,000 | 27 | 44 | 54 | 94 | 9,603 |
| Arena Reset | 20,000 | 19 | 20 | 27 | 33 | 191 |
| Arena Release | 20,000 | 21 | 22 | 32 | 47 | 250 |

Fast paths approach the 10 ns clock floor. With 4,000 samples only about four points inform the P99.9 tail. Growth of
a 256 KiB Chunk showed higher conditional latency than 64-, 256-, and 1,024-Block refills. An upstream malloc/mmap
path is a possible explanation, with no syscall tracing in the study. Bump samples include some Chunk activation, and
Arena growth sampled a particular small Slab. Workload-wide P99 depends on path frequency. Repeated first-write
fixtures can reuse warm pages. Their P99 direction differed from the 4 MiB batch median improvement and gives no
cold-page tail result. [Full quantiles](data/tail_latency.csv) · [Raw samples](data/raw-evidence.zip)

## Assembly and Hardware Counters

The study ran 13 fixed-iteration diagnostics five times each, with 768,000 work items per process. The selected rows
below divide process-wide counts by that total. Initialization, preparation, reclamation and loop control remain in
the measurement.

| Probe | Cycles/work item | Instructions/work item |
| --- | ---: | ---: |
| FixedBlockPool allocate/return | 7.10 | 23.64 |
| new/delete | 36.47 | 147.65 |
| PMR Pool | 70.29 | 332.65 |
| ObjectPool pair | 16.34 | 85.64 |
| Manual object pair | 15.94 | 82.64 |
| Arena ordinary trace | 13.62 | 51.67 |
| Runtime Modulo padding | 11.99 | 22.73 |
| Runtime Bit-mask padding | 4.64 | 16.72 |
| Large-first mixed trace | 42.78 | 104.96 |
| Bump-first mixed trace | 44.23 | 103.95 |
| Pre-touch OFF | 5.59 | 20.63 |
| Pre-touch ON | 6.03 | 20.85 |

CPU 2 used the `cpu_core` PMU. Raw data preserve running ratios, cache and branch events, faults, task-clock and
migrations. Hardware events reflect the permitted user-space scope. A fault count alone cannot isolate its cycle cost.
Large-first recorded slightly more instructions and fewer cycles than Bump-first in this trace. The direction of one
counter does not establish a mechanism. Release assembly confirms the alignment instructions and exposes independent
allocator probe entry points. [Process counter CSV](data/perf_process.csv) · [Raw perf
evidence](data/raw-evidence.zip) · [Assembly](data/assembly/)

## Limitations and Verification

- One host, one thread, and one compiler. CPU 2 shared a core with CPU 3. Frequency, sibling activity and background
  load remained uncontrolled.
- Five run means and min–max bars describe repeat dispersion. They supply neither single-operation percentiles nor
  significance intervals. High CV and paired decision cases received a longer recheck, including Immediate,
  ObjectPool, Chunk 4→5, Large-first, first write and partial utilization. All formal runs were retained. [Recheck
  selection](data/reruns.txt)
- Pause boundaries affect short operations. Fresh Pool describes allocator state. malloc can recycle warm pages and
  cache lines. The anonymous mmap diagnostics are separate evidence. Actual THP placement was uncontrolled.
  `getrusage` faults are phase deltas, and current and peak RSS describe the process with different time scopes.
- PMR counters cover upstream requests. Descriptor heap estimates derive from capacities and object sizes and exclude
  malloc rounding. perf covers the diagnostic process and cannot attribute misses to single instructions.
- Pools allow individual return and Arena uses bulk reclamation. The test suite covers observed behavior on this
  configuration. Direct SmallVector metadata-allocation failure was outside its injected coverage.

Historically, publication CTest passed **288/288** in Debug, Release, and ASan + UBSan with leak detection. Release
reported two existing `SmallVector<NoDefault>` `-Warray-bounds` diagnostics. Debug, instrumented tests and Release
benchmark fixture builds had zero compiler warnings, and the sanitizer checks reported no diagnostics. Release dry
runs passed **352/352** allocator and **844/844** container cases. Core integrity covered **8 headers** and **12 test
files**. Replay reproduced **19 CSVs** and **23 PNG/SVG pairs**. The later directory reorganization repeated the
correctness, fixture, and replay checks. This report consolidation uses the historical execution evidence. [Original
publication validation](data/validation.md) · [Core integrity record](data/core-integrity.txt) · [Directory
reorganization validation](../organization-validation.md)

## Design Conclusions

The release keeps direct fixed-block recycling, typed ObjectPool and Arena bulk semantics. SmallVector avoids early
descriptor allocations. Intrusive header packing and Pool density need a steadier end-to-end comparison. Geometric
growth trades fewer refills for retained capacity. Reset and Release fit different reuse lifetimes. The runtime mask
has like-for-like timings and assembly support, and Large-first depends on the trace. These policy experiments inform
future designs. Pre-touch fits workloads with an explicit preparation budget and page-fault latency requirements.

## Deferred Experiments

The current suite leaves Minimal Bump, full memset, concurrent allocation, THP tuning and external allocators for
future comparisons. Priority studies include the SmallVector 4→5 boundary, page-fault movement between reserve and
first write, and isolation of dynamic thresholds from geometric growth. MyCppAllocator can investigate steadier Pool
density, more upstreams, matched PMR adapters, cross-platform alignment code generation and tighter CPU isolation.

## Reproduction

### Replay the Published Data

Run from the repository root. The archive contains the manifest, raw process JSONs, diagnostics, and
`execution/commands.txt`. Analysis writes `processed/` and, with `--plots`, `figures/` to the extraction directory.
Use Python 3 and a Python environment with Matplotlib for the last command.

```sh
data=docs/benchmarks/allocator/data
(cd "$data" && sha256sum -c raw-evidence.zip.sha256)
results=$(mktemp -d)
unzip -q "$data/raw-evidence.zip" -d "$results"
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
diff --strip-trailing-cr "$results/processed/summary.csv" "$data/summary.csv"
diff --strip-trailing-cr "$results/processed/tail_latency.csv" "$data/tail_latency.csv"
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

### Build and Rerun

Use Linux, a C++20 compiler, CMake, Ninja and Google Benchmark 1.9+. Pass `-DMYCPPCONTAINER_FETCH_BENCHMARK=ON` to
fetch the pinned v1.9.4, optionally with `-DMYCPPCONTAINER_BENCHMARK_ARCHIVE=/path/to/benchmark-v1.9.4.tar.gz`. The
independent allocator targets require no LLVM. Set CPU to an allowed logical CPU from `taskset -pc $$`. Intel hybrid
Linux exposes P-cores under `/sys/bus/event_source/devices/cpu_core/cpus`. The study used CPU 2. Diagnostics use
`taskset`, `perf`, `nm`, and `objdump`.

```sh
cmake -S . -B build/allocator-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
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

Run those phases serially. The recheck measures at 0.08 s. Its `--min-time 0.02` identifies the original formal
configuration. Results bind the executable checksum, CPU and formal arguments. Reuse those settings when resuming and
choose an unused directory for a changed setup. [Focused runner example and build
switches](../../../benchmarks/allocator/README.md)

### Package the Local Handoff

The full local packager verifies the study checkout, executable, preflight source hashes, all formal and recheck
samples, and the prepared handoff reports. Run it with the matching study checkout and local results, alongside the
study's `preflight/`, `logs/` and `release/` directories. The public ZIP supplies the replay above.
[Packager](../../../benchmarks/allocator/scripts/package_allocators.py) · [Original handoff and public archive
provenance](data/README.md)

From the current repository root, copy the relocated tools into an isolated checkout with the measured HEAD and
restored source snapshot. Use a copy of the local study directory.

```sh
checkout=/path/to/isolated-measurement-worktree
study=/path/to/copied-local-study
handoff=MyCppContainer-Allocator-Benchmark-Results
mkdir -p "$checkout/benchmarks/allocator/scripts"
cp benchmarks/allocator/scripts/package_allocators.py benchmarks/allocator/scripts/run_allocators.py \
  "$checkout/benchmarks/allocator/scripts/"
python3 "$checkout/benchmarks/allocator/scripts/package_allocators.py" "$study/$handoff"
(cd "$study" && sha256sum -c "$handoff.zip.sha256")
```
