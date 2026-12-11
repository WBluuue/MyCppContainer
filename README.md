# MyCppContainer

## Overview

MyCppContainer is a completed C++20 header-only library for learning modern
containers, RAII ownership, and memory allocation. Two reproducible
performance studies publish their workloads, measurement methods, and raw
evidence alongside the library.

| Scope | Count |
| --- | ---: |
| Core components | 6 |
| Correctness tests | 288 |
| Formal Container Benchmark cases | 844 |
| Formal Allocator Benchmark cases | 352 |
| Formal performance cases across both studies | 1,196 |
| Allocator single-operation latency samples | 292,000 |

- Container Benchmark · [English](docs/benchmarks/container/README.md) · [简体中文](docs/benchmarks/container/README.zh-CN.md)
- Allocator Benchmark · [English](docs/benchmarks/allocator/README.md) · [简体中文](docs/benchmarks/allocator/README.zh-CN.md)

## Performance Evaluation

### Container Benchmark

The four implementations share the same Release fixtures. SmallVector
comparisons use eight inline slots unless stated otherwise. Values below are
CPU-time medians over five repetitions on the recorded Linux x86-64 host.

| Workload (ns per complete workload) | `std::vector` | MyCppContainer Vector | MyCppContainer SmallVector | LLVM SmallVector |
| --- | ---: | ---: | ---: | ---: |
| Repeated copy assignment, 64 `int` values, warmed target | 2.94 | 10.13 | 12.06 | 3.20 |

![Natural int append around the inline capacity](docs/benchmarks/container/figures/a-small-append.svg)

- In the four-`int` natural append workload, MyCppContainer SmallVector took
  4.96 ns end to end, Vector took 25.98 ns, and LLVM SmallVector took 3.95 ns.
  Inline storage avoids acquiring a heap buffer for the small workload.
- For 64 `int` values, reserving capacity once reduced Vector's total append
  time from 70.58 to 30.73 ns, including the reserve call. With reserve,
  SmallVector took 40.88 ns and `std::vector` took 31.07 ns.
- SmallVector's natural append time rose from 7.04 ns at eight elements to
  14.3 ns at nine. The isolated overflow experiment starts at full inline
  capacity and times one append with fixture setup outside the interval.
- Copy assignment stages an independent copy in the local containers.
  Capacity reuse benefits the warmed `std::vector` and LLVM targets. The
  study also measures trivial 64 B values and short and long strings.
  String SSO and each container's storage policy affect different allocations.

![Repeated copy assignment by element type](docs/benchmarks/container/figures/d-copy-assignment.svg)

The study records capacity trajectories, storage modes, operation counts,
and read throughput separately. [Container results and timing scopes](docs/benchmarks/container/README.md)

### Allocator Benchmark

The study compares direct APIs with equivalent workload boundaries where
possible. The fixed-block comparison below uses a prepared pool, 64 B Blocks,
16 B alignment, and a batch of 4,096 allocations with LIFO returns. Each value
is median CPU nanoseconds per allocation/deallocation pair over five processes.

| Allocator | ns/pair |
| --- | ---: |
| FixedBlockPool, Growable | 2.63 |
| Direct `operator new/delete` | 17.38 |
| `std::pmr::unsynchronized_pool_resource` | 14.13 |

This workload gave the Growable pool speed ratios of about **6.6×** against
direct new/delete and **5.4×** against PMR Pool. Reserve and return-order
sweeps separate capacity preparation from hot reuse.
[Fixed-block analysis](docs/benchmarks/allocator/report.md#fixedblockpool-analysis)

![Fixed-block allocation and reuse](docs/benchmarks/allocator/figures/fixed-reuse.svg)

- **ObjectPool and manual FixedBlockPool.** The 64 B immediate recheck took
  1.197 and 1.203 ns/pair, respectively. Both arms construct, observe, and
  destroy the same type. [ObjectPool analysis](docs/benchmarks/allocator/report.md#objectpool-analysis)
- **Arena and `std::pmr::monotonic_buffer_resource`.** The ordinary mixed-size,
  mixed-alignment trace favored monotonic at 1.86 versus 3.95 ns/allocation.
  Some 64 KiB mixed traces favored Arena. [Arena analysis](docs/benchmarks/allocator/report.md#arenaallocator-analysis)
- **Arena design controls.** Runtime Modulo and Bit-mask took 3.83 and 2.11
  ns/allocation in the mixed-alignment trace. Both constant-alignment probes
  compiled to a mask. Geometric growth mainly changed upstream calls and
  retained storage. Reset retained the first ordinary Slab and reduced
  measured cycle time relative to Release for the tested fixed-size batches.
  [Design-control data](docs/benchmarks/allocator/data/arena_variants.csv) · [Reset and Release](docs/benchmarks/allocator/report.md#arenaallocator-analysis)

![Arena allocation across request traces](docs/benchmarks/allocator/figures/arena-batches.svg)

### Chunk Management

The benchmark compares `std::vector`, `SmallVector<…, 4>`, and an intrusive
Chunk list. SmallVector kept the first four descriptors in the Pool object
without a separate metadata allocation. The reference Pool grew from 64 B
with vector to 224 B with SmallVector. The intrusive variant combines its
header and Block storage in one upstream request.

![Traversal of initialized Chunk descriptors](docs/benchmarks/allocator/figures/chunk-traversal.svg)

Contiguous metadata traversed 1,024 descriptors in about one fifth of the
list's time. Ordinary allocate and return fast paths usually bypass Chunk
metadata, and the end-to-end cases showed no comparable gain. The Pool
Density rechecks remained too noisy to establish a ranking.
[Chunk management analysis](docs/benchmarks/allocator/report.md#chunk-management-analysis)

### Pre-touch and Page Faults

The four arms are Growable, Growable + Pre-touch, Reserve, and Reserve +
Pre-touch. The anonymous `mmap` diagnostic showed that reserving address
space can leave pages untouched. Growable + Pre-touch moved the minor faults
into dynamic growth. Reserve + Pre-touch moved them into initialization.

![Minor page faults by phase](docs/benchmarks/allocator/figures/pretouch-faults.svg)

For the 4 MiB workload (65,536 × 64 B, 1,024 Blocks per Chunk), the
reserve-and-first-write recheck dropped from **8.60 to 2.62 ns/Block**
with Pre-touch, about **69.6%**. Formal full-lifecycle medians grew from
**0.652 to 0.770 ms/batch**, about **18.2%**. Low utilization can amplify
RSS and initialization costs. The phase and batch measurements establish
cost placement. Cold-page P99 and P99.9 improvements remain unverified.
[Pre-touch analysis](docs/benchmarks/allocator/report.md#fixedblockpool-pre-touch-analysis)

![Pre-touch initialization and full-lifecycle costs](docs/benchmarks/allocator/figures/pretouch-lifetime.svg)

### Tail Latency

| Conditioned operation | P50 (ns) | P99 (ns) | P99.9 (ns) |
| --- | ---: | ---: | ---: |
| Clock-only baseline | 10 | 11 | 11 |
| FixedBlockPool Free List fast path | 10 | 12 | 13 |
| FixedBlockPool Chunk growth, 4,096 Blocks / 256 KiB, Pre-touch off | 675 | 2,994 | 4,357 |
| Arena dedicated Large allocation | 27 | 54 | 94 |

![Single-operation fast and slow paths](docs/benchmarks/allocator/figures/tail-latency.svg)

The samples include single-operation `steady_clock` overhead. Each percentile
is conditional on its prepared path. A workload-wide P99 would depend on those
paths' frequencies. Fast-path observations approach the clock baseline, and
the Bump Pointer fixture includes occasional Chunk activation. Larger Chunks
can produce visible spikes. A different upstream malloc/mmap path is one
possible explanation, with no syscall trace to establish it.
[Tail-latency analysis and raw samples](docs/benchmarks/allocator/report.md#tail-latency)

### Key Findings

| Finding | Evidence |
| --- | --- |
| Inline storage helps small natural append. Staged copy assignment carries a cost on warmed targets. | [Container results](docs/benchmarks/container/README.md) |
| Fixed-block reuse reduces per-pair cost on the measured hot workloads. Arena results vary by request trace. | [Fixed-block and Arena results](docs/benchmarks/allocator/report.md) |
| Inline Chunk metadata avoids early heap requests. Pure traversal and end-to-end allocation measure different paths. | [Chunk results](docs/benchmarks/allocator/report.md#chunk-management-analysis) |
| Capacity and Pre-touch policies shift work across initialization, refill, and use. | [Pre-touch results](docs/benchmarks/allocator/report.md#fixedblockpool-pre-touch-analysis) |

## Design Highlights

### Containers and Ownership

RAII manages allocations and deletion policies. Vector and SmallVector keep
raw capacity separate from live elements and forward emplacement arguments
directly. SmallVector uses aligned inline storage, relocates live elements
on overflow, and transfers heap ownership on moves. UniquePtr moves its
resource and deletion policy together.

### Memory Allocation

FixedBlockPool combines a Bump Pointer for fresh Blocks and an intrusive
Free List for reuse. It supports fixed and growable capacity and borrows a PMR
upstream. ArenaAllocator manages geometrically growing Slabs and dedicated
Large allocations, with bulk reclamation through Reset or Release.

### Correctness and Exception Safety

Growth checks alignment and integer bounds before changing state. Construction
tracks live elements for rollback, and the choice between moving and copying
drives conditional `noexcept` and exception guarantees. Tail-first emplacement
protects self-aliasing arguments. Staged assignment protects sources owned
indirectly by existing destination elements.

## Testing and Correctness

| Suite | Vector | UniquePtr | SmallVector | FixedBlockPool | ObjectPool | ArenaAllocator | PoolChunk | Smoke |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Catch2 cases | 88 | 51 | 66 | 38 | 9 | 22 | 13 | 1 |

| Configuration | Historical allocator publication | Repository reorganization |
| --- | ---: | ---: |
| Debug | 288/288 | 288/288 |
| Release | 288/288 | 288/288 |
| Debug with ASan, UBSan, and leak detection | 288/288 | 288/288 |

Both validation rounds reproduced two existing GCC Release
`-Warray-bounds` warnings for the SmallVector `NoDefault` test path.
The sanitized runs reported no diagnostics. `smallvector-baseline` identifies
the earlier 206-case container baseline. `allocator-baseline` identifies the
288-case correctness baseline. [Container record](docs/benchmarks/container/data/correctness.txt) ·
[Publication validation](docs/benchmarks/allocator/validation.md) ·
[Reorganization validation](docs/benchmarks/organization-validation.md)

## Quick Start

### Requirements

Use a C++20 compiler, CMake 3.20+, Ninja, and Catch2 3 for the tests. The
optional benchmarks require Google Benchmark 1.9+. The Container suite
also requires a C compiler and installed LLVM development headers and
CMake package. Allocator diagnostics use Linux APIs.

### Build and Test

```sh
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug --parallel 2
ctest --test-dir build/debug --output-on-failure
```

For sanitizers, configure a separate Debug tree with
`-DMYCPPCONTAINER_ENABLE_SANITIZERS=ON` and run CTest with
`ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1`.

### Run Benchmarks

```sh
cmake -S . -B build/benchmarks -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_BENCHMARKS=ON -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON
cmake --build build/benchmarks --target container_lab_benchmarks allocator_benchmarks allocator_diagnostics --parallel 2
build/benchmarks/benchmarks/container/container_lab_benchmarks --benchmark_dry_run
build/benchmarks/benchmarks/allocator/allocator_benchmarks --benchmark_dry_run
```

For the pinned Google Benchmark fallback, independent build options, or
analysis and plotting commands, see the [benchmark guide](benchmarks/README.md).

## Components

| Component | Responsibility |
| --- | --- |
| `Vector<T>` | Resizable contiguous heap storage and value semantics |
| `UniquePtr<T, Deleter>` | Move-only ownership of a single object |
| `SmallVector<T, N>` | Contiguous storage with inline capacity and heap overflow |
| `FixedBlockPool` | Reusable fixed-size Blocks from Chunks |
| `ObjectPool<T>` | Typed construction and destruction over a fixed-block pool |
| `ArenaAllocator` | Aligned variable-size allocation with Slab ownership and bulk reclamation |

[Component contracts and examples](docs/components.md)

## Project Structure

```text
include/mycppcontainer/     Public headers and internal PoolChunk
examples/                   Library demo
tests/                      Catch2 correctness and regression cases
benchmarks/container/       Container fixtures, LLVM comparison, and tools
benchmarks/allocator/       Allocator fixtures, diagnostics, and tools
docs/components.md          Component contracts and examples
docs/benchmarks/container/  Container report, figures, and data
docs/benchmarks/allocator/  Allocator report, figures, and data
```

## Limitations

- The single-threaded allocators implement focused storage policies. Callers
  manage user-object lifetimes and keep upstream resources alive. General
  malloc replacement and STL/PMR adapters are outside the project's scope.
- The containers implement a subset of STL operations and ownership policies.
  See the [component contracts](docs/components.md#limitations).
- Results reflect the documented Linux x86-64 toolchain and workloads. The
  two Release warnings remain open. [Container limitations](docs/benchmarks/container/README.md#limitations-and-verification) ·
  [Allocator limitations](docs/benchmarks/allocator/limitations.md)

## Roadmap

The six components and both studies complete MyCppContainer. SharedPtr and
SegregatedPoolAllocator are outside its final scope. Further allocator work,
including PMR/STL integration and size-class policies, is planned for the
separate MyCppAllocator project.

## References

- [LLVM SmallVector](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/ADT/SmallVector.h) · [EASTL fixed_vector](https://github.com/electronicarts/EASTL/blob/master/include/EASTL/fixed_vector.h)
- [EASTL fixed pool](https://github.com/electronicarts/EASTL/blob/master/include/EASTL/internal/fixed_pool.h) · [LLVM Recycler](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/Support/Recycler.h) · [LLVM BumpPtrAllocator](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/Support/Allocator.h)
- [libstdc++ sources](https://gcc.gnu.org/git/?p=gcc.git;a=tree;f=libstdc%2B%2B-v3) · [Google Benchmark](https://github.com/google/benchmark) · [Catch2 integration](tests/CMakeLists.txt)
