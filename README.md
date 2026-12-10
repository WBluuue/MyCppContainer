# MyCppContainer

## Overview

MyCppContainer is a completed educational C++20 systems programming project.
Its six header-only components cover generic containers, RAII ownership,
exception safety, object lifetime, memory alignment, memory pools, and arena
allocation. They use the `mycppcontainer` namespace.

Two optional benchmark suites explore cache locality, allocation strategies,
hardware profiling, operation-level tail latency, and the effect of page faults
and Pre-touch. They publish measured workloads, raw evidence, and reproduction
commands. [Container study](docs/benchmarks/README.md) ·
[Allocator study](docs/benchmarks/allocator/README.md)

## Components

`mycppcontainer::Vector<T>` provides:

- Default construction, destruction, constrained copy construction/assignment,
  and `noexcept` move construction/assignment.
- `size()`, `capacity()`, `empty()`, and `reserve()` for empty or nonempty vectors.
- `push_back(const T&)`, `push_back(T&&)`, and forwarding `emplace_back()`
  with automatic growth; `emplace_back()` returns the new element by reference.
- Const-correct `operator[]`, `front()`, `back()`, and `data()`.
- `clear()` and `pop_back()` that retain allocated capacity.
- Pointer `iterator`/`const_iterator` aliases and
  `begin/end/cbegin/cend`, including range-for and standard algorithm use.
- Support for non-default-constructible, move-only, and over-aligned elements,
  subject to each operation's construction requirements.

`mycppcontainer::UniquePtr<T, Deleter>` provides:

- Default and explicit pointer construction, destruction, deleted copies,
  and `noexcept` move construction/assignment with self-move protection.
- `get()`, `operator*`, `operator->`, and explicit `operator bool`.
- `release()`, `reset()`, and member `swap()` with self-swap protection.
- A default `std::default_delete<T>` policy, custom value deleters, and
  const/mutable `get_deleter()` access.
- Stateful, stateless, move-only, and non-default-constructible deleters,
  with construction constrained by the policy's capabilities.
- `[[no_unique_address]]` storage for the policy and a forwarding
  `mycppcontainer::make_unique<T>(args...)` factory for single objects.

`mycppcontainer::SmallVector<T, N>` provides contiguous storage with `N > 0`
inline slots, plus heap growth, `reserve`, append, element access, pointer
iterators, and copy/move operations. See the header for type constraints and
storage-mode and exception-safety details.

### FixedBlockPool

Include `<mycppcontainer/fixed_block_pool.hpp>` to use
`mycppcontainer::FixedBlockPool`. Construct it with a positive Block size,
a power-of-two alignment, and a positive Block count per Chunk. The optional
PMR upstream defaults to `std::pmr::new_delete_resource()`. Keep it alive
until the pool is destroyed. The pool computes a stride and effective
alignment that accommodate both the requested layout and its free-list node.

- `allocate()` returns one Block of raw storage. It reuses a returned Block
  before using the current Chunk's unused storage.
- `deallocate(ptr) noexcept` returns a live allocation to the pool. Pass the
  start of a Block still checked out from this pool, or `nullptr` for a no-op.
  Finish any required object destruction before returning the Block.
- `reserve_blocks(n)` prepares capacity for at least `n` total Blocks when
  needed, rounding up to whole Chunks. Existing allocations stay valid.
- `release() noexcept` returns every Chunk, invalidates previous allocations,
  and leaves the pool ready for lazy reuse. Destroy user objects before
  releasing or destroying the pool.

`CapacityPolicy::Fixed` is the default. It can acquire its first Chunk on
demand and accepts explicit reserves. Once held capacity is exhausted, it
throws `std::bad_alloc`. `CapacityPolicy::Growable` can acquire additional
Chunks on demand. `capacity_blocks()` and `chunk_count()` report held storage.
`block_size()`, `alignment()`, `stride()`, `blocks_per_chunk()` and
`chunk_bytes()` report the layout.

```cpp
#include <mycppcontainer/fixed_block_pool.hpp>
#include <memory>
#include <memory_resource>

int main()
{
    mycppcontainer::FixedBlockPool pool(
        sizeof(int), alignof(int), 16, *std::pmr::new_delete_resource(),
        mycppcontainer::CapacityPolicy::Growable
    );
    pool.reserve_blocks(32);
    void* block = pool.allocate();
    auto* value = std::construct_at(static_cast<int*>(block), 42);
    std::destroy_at(value);
    pool.deallocate(block);
}
```

### ObjectPool V0

Include `<mycppcontainer/object_pool.hpp>` to use
`mycppcontainer::ObjectPool<T>`. The pool takes a Block count per Chunk, a
borrowed PMR upstream that defaults to `std::pmr::new_delete_resource()`, and a
`mycppcontainer::CapacityPolicy` that defaults to `Fixed`. Keep the upstream
alive for the pool's lifetime. `T` must be a complete, non-array object type
without const or volatile qualification and with a nonthrowing destructor.
The pool is single-threaded, noncopyable and nonmovable.

- `create(args...)` forwards arguments to `T` and returns a live `T*`. If
  construction throws, the pool returns the Block to its free list and
  propagates the exception. Chunk capacity acquired during the call may remain.
- `destroy(ptr) noexcept` requires a live object from `create` on the same
  pool. It ends the object's lifetime and makes its Block available for reuse.
- `reserve_objects(n)` requests total object storage capacity, rounded up to
  whole Chunks. It constructs zero objects and makes no page-prefault guarantee.
- `release() noexcept` returns held Chunks and leaves the pool reusable.
  Pair every successful `create` with `destroy`, and finish all such calls
  before releasing or destroying the pool.

`Fixed` acquires a first Chunk on demand and accepts explicit reservations.
Once that capacity is exhausted, a request without a returned Block throws
`std::bad_alloc`. `Growable` can acquire another Chunk on demand.

```cpp
#include <mycppcontainer/object_pool.hpp>
#include <string>

int main()
{
    mycppcontainer::ObjectPool<std::string> pool(8);
    pool.reserve_objects(8);
    auto* message = pool.create("hello");
    pool.destroy(message);
    pool.release();
}
```

### ArenaAllocator

Include `<mycppcontainer/arena_allocator.hpp>` to use
`mycppcontainer::ArenaAllocator`. It acquires raw storage lazily from a
borrowed PMR upstream that defaults to `std::pmr::new_delete_resource()`.
Use it from one thread and keep upstream callbacks non-reentrant. The
upstream must outlive the arena and satisfy the PMR resource contract.
The initial ordinary Slab size defaults to 4096 bytes.

- `allocate(bytes, alignment)` returns raw storage. Use a positive byte count
  and a nonzero power-of-two alignment. The default is
  `alignof(std::max_align_t)`. Ordinary allocations advance a bump pointer in
  the active Slab. Each new ordinary Slab doubles the planned size for the next
  refill, saturating at the Slab size limit.
- Requests larger than the next planned ordinary Slab size get a dedicated
  Slab using the requested size and alignment. The request leaves the ordinary
  cursor and growth state intact. Allocations keep their addresses across Slab
  growth.
- `reset() noexcept` returns every Large Slab and all ordinary Slabs after the
  first. It rewinds the retained Slab and restores the next ordinary Slab size
  and large-allocation threshold to the saturated double of the initial size.
  With zero ordinary Slabs, `reset()` has the same effect as `release()`.
- `release() noexcept` returns all Slabs and restores the initial Slab size as
  the next ordinary Slab size and large-allocation threshold. Allocation remains
  lazy on reuse.

Both operations invalidate all previous allocations, including those in a
retained Slab. They keep the existing metadata capacity and acquire no new
storage. The caller manages object lifetimes and must finish any required
destruction and resource cleanup before `reset()`, `release()` or arena
destruction.

```cpp
#include <mycppcontainer/arena_allocator.hpp>

int main()
{
    mycppcontainer::ArenaAllocator arena(1024);
    (void)arena.allocate(64, 16);
    arena.reset();
    (void)arena.allocate(8192, 64);
    arena.release();
}
```

### Allocator limits

Use the three allocators from one thread with non-reentrant upstream
resources. They are noncopyable and nonmovable. Their upstream resources
determine supported alignments and when returned storage is reclaimed. Arena
allocations are reclaimed in bulk. Its alignment arithmetic assumes the
pointer representation of the validated Linux x86-64 target. Access to a
returned Block violates the contract even while its backing Chunk is live.
The allocators provide focused storage policies. Standard STL allocator and
`std::pmr::memory_resource` adapters are outside their scope.

## Design highlights

Vector separates raw storage from element lifetime through `allocator_traits`.

- **Storage and lifetime:** `std::allocator<T>` and `std::allocator_traits`
  allocate raw storage separately from constructing elements. Only
  `[0, size())` contains live objects; `size() <= capacity()` is maintained.
- **Ownership:** the Rule of Five gives copies independent storage and transfers
  storage on moves. Moved-from vectors become empty with null storage and zero
  capacity. Self-copy and self-move assignment preserve the object.
- **Growth:** automatic append starts at capacity one, then doubles with an
  overflow guard and saturation at the allocator limit. `reserve(n)` never
  shrinks and leaves size unchanged.
- **Forwarding and aliasing:** emplacement forwards arguments directly into
  storage. During growth, the new tail is constructed before relocating old
  elements so arguments such as `v[0]` are consumed while still valid.
- **Exception safety:** relocation uses `std::move_if_noexcept`; failure cleans
  up completed objects and the new allocation before propagating the exception.
  Copy assignment prepares a complete copy before replacing the target.
  The limits of these guarantees are described below.

Copying allocates capacity equal to the source size; copying an empty vector
produces null storage and zero capacity. Copy assignment does not reuse spare
target capacity. These are deliberate policies of this implementation.

UniquePtr stores a pointer and its deletion policy as one ownership unit.
Moves and swaps transfer both. Move assignment releases the old destination
resource with its old policy before replacing the policy. `reset()` publishes
the replacement pointer before cleaning up the old resource. Empty ownership
does not invoke the deleter. `release()` transfers deletion responsibility to
the caller and retains the stored policy.

The factory forwards arguments directly into the new object, allowing T itself
to be immovable. Construction failures propagate, and the new expression
reclaims its allocation if initialization throws. Empty policy storage may
overlap other storage through `[[no_unique_address]]`; exact object size depends
on the implementation and ABI.

SmallVector keeps an aligned raw buffer inside the container and uses the heap
after overflow. Its Rule of Five distinguishes inline element transfer from
heap ownership transfer. Conditional `noexcept` and constraints reflect the
element operations available on each path. The assignment paths prepare
independent storage before destroying elements that could own the source
container. Both vector types expose contiguous pointer iterators. Failed
construction cleans up the completed destination prefix.

## Project Structure

```text
.
├── AGENTS.md
├── CMakeLists.txt
├── README.md
├── .gitignore
├── include/mycppcontainer/
│   ├── arena_allocator.hpp
│   ├── config.hpp
│   ├── detail/pool_chunk.hpp
│   ├── fixed_block_pool.hpp
│   ├── object_pool.hpp
│   ├── small_vector.hpp
│   ├── unique_ptr.hpp
│   └── vector.hpp
├── benchmarks/            # Container and allocator benchmarks and tooling
├── docs/benchmarks/       # Both studies, figures, and published evidence
├── examples/
│   ├── CMakeLists.txt
│   └── main.cpp
└── tests/                 # Catch2 container, allocator, and smoke cases
```

`mycppcontainer` is a CMake INTERFACE target.
`container_lab_demo` currently prints the library's major version;
`container_lab_tests` contains the Catch2 suite. Generated build files are ignored.

## Requirements

| Component | Requirement | Verified environment |
| --- | --- | --- |
| Compiler and standard library | C++20 support | GCC 16.2.1 |
| CMake / CTest | CMake 3.20 or newer, as declared by the project | 4.5.1 |
| Build tool | Ninja for the commands below; no project minimum is specified | 1.13.2 |
| Test framework | Catch2 3 with its CMake package | 3.16.1 |
| Platform | Current validation covers Linux | Linux |

Catch2 is required when `BUILD_TESTING=ON`, which is the default. The regular
build uses an installed Catch2 package. For a nonstandard
installation prefix, set `CMAKE_PREFIX_PATH` during configuration. CTest is
provided with CMake.

The versions above record the validation environment, not minimum supported
compiler or Ninja versions. Other toolchains and the declared minimum CMake
version have not been separately validated; dependencies are not version-locked.

## Build and Test

Run from the repository root. These commands target the verified Linux/GNU
environment and enable the warning flags used during acceptance.

```bash
cmake -S . -B build/debug -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DMYCPPCONTAINER_ENABLE_SANITIZERS=OFF \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build build/debug --parallel
ctest --test-dir build/debug --output-on-failure

cmake -S . -B build/release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON \
  -DMYCPPCONTAINER_ENABLE_SANITIZERS=OFF \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
cmake --build build/release --parallel
ctest --test-dir build/release --output-on-failure
```

To build without the test dependency, configure a separate directory with
`-DBUILD_TESTING=OFF`. The example target is still built.

## Sanitizers

`MYCPPCONTAINER_ENABLE_SANITIZERS` defaults to `OFF`. When enabled, ASan/UBSan
compile and link flags are PRIVATE to `container_lab_tests`; they do not
propagate through the interface library or instrument the example.
The current flags are validated on Linux/GCC; other configurations are unverified.

```bash
cmake -S . -B build/sanitized -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DMYCPPCONTAINER_ENABLE_SANITIZERS=ON \
  -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"

ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  cmake --build build/sanitized --parallel --verbose

ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
  ctest --test-dir build/sanitized --output-on-failure
```

The build also runs Catch2 test discovery. Its verbose output should show
`-fsanitize=address,undefined` on test compilation and linking, and
`-fno-omit-frame-pointer` on test compilation.

## Testing and correctness

### Allocator correctness baseline

`allocator-baseline` identifies the correctness baseline for FixedBlockPool,
ObjectPool and ArenaAllocator. Full Debug, Release and ASan/UBSan runs each
passed 288/288 CTest cases. The suite includes 38 FixedBlockPool, 9 ObjectPool,
22 ArenaAllocator, 13 PoolChunk and 206 container and smoke cases. The sanitizer
run included leak detection. The Release build reproduced two existing
`SmallVector<NoDefault>` `-Warray-bounds` warnings.
The publication recheck again passed 288/288 in each configuration.
[Publication validation](docs/benchmarks/allocator/validation.md)

### Container performance baseline

The measured source is the commit identified by `smallvector-baseline`. Its
measurement-round checks covered 88 Vector, 51 UniquePtr, 66 SmallVector and
one smoke case.

| Configuration | Baseline passed / total | Publication recheck |
| --- | ---: | --- |
| Debug | 206 / 206 | 206 / 206 |
| Release (`-O3 -DNDEBUG`) | 206 / 206 | Benchmark built and ran the 50-case four-container smoke |
| Debug + ASan/UBSan with leak detection | 206 / 206 | Baseline evidence |

Tests cover object lifetimes, copy/move ownership, self-reference, exception
cleanup, alignment, and indirect source ownership during SmallVector
assignment. The warning-enabled Release correctness build emitted two
`-Warray-bounds` diagnostics through the existing `NoDefault` test path.
Their cause remains under investigation. See the
[baseline correctness record](docs/benchmarks/baseline/correctness.txt).

## Limitations

- Vector provides a subset of the STL interface: no `at()`, `insert()`, `erase()`,
  `resize()`, range/initializer-list constructors, or reverse iterators.
  `at()` is intentionally outside the current core scope.
- Allocation is fixed to `std::allocator<T>`; allocator customization and
  propagation policies are not implemented. Element destructors must not throw.
- `operator[](i)` requires `i < size()`. `front()`, `back()`, and
  `pop_back()` require a nonempty vector. These operations perform no checks.
- A non-null `data()` does not imply live elements. Spare capacity must not be
  accessed as constructed objects, and `end()` must not be dereferenced.
- Reallocation invalidates element pointers, references, and iterators.
  Capacity-preserving append keeps existing element addresses, but changes the
  end boundary. Removal invalidates references to destroyed elements; reacquire
  endpoints after size changes.
- Strong rollback for `reserve()` and growth relies on copying being available
  or moving being nonthrowing. If a move-only element's move throws, old values
  may change; cleanup and storage/lifetime validity are retained, assuming the
  element remains safely destructible. Constructor side effects on arguments,
  including an internal element passed as a move source, are not rolled back.

UniquePtr contracts and limits:

- Only single-object ownership with `T*` and ordinary value deleters is supported.
  Arrays, fancy pointers, reference deleters, converting moves, and complete
  constexpr/STL interface compatibility are outside the current scope.
- A pointer must have one deleting owner and be compatible with its policy.
  The default policy requires scalar-delete-compatible storage and a complete T
  at deletion. Destruction and all policy operations used by the owner must not
  throw. Default and pointer-only construction require a nothrow
  default-constructible policy.
- Dereference and member access require a non-null pointer. `get()` borrows
  access. `release()` leaves the caller responsible for arranging compatible
  cleanup. A replacement passed to `reset()` must be independently adoptable;
  nonempty `p.reset(p.get())` is outside the contract.
- A moved-from owner has a null pointer and its policy's moved-from state.
  Before adopting a new resource, ensure that policy remains compatible or
  assign another complete owner. Changes through `get_deleter()` must also
  preserve resource compatibility.
- The factory uses the default deleter. Array and custom-deleter factories are
  outside the current scope. Constructor effects on forwarded arguments are
  not rolled back after failure.

## Performance evaluation

### Container benchmark

The optional suite compares `std::vector`, `mycppcontainer::Vector`,
`mycppcontainer::SmallVector`, and LLVM `SmallVector`. It covers object layout,
append and growth, copy and move, access, object operation counts, and container
density. The standard SBO comparison uses eight inline slots.

The baseline uses GCC 16.2.1, LLVM 23.1.5 and Google Benchmark 1.9.4 on an
Intel Core i9-14900HX P-core. It reports Release CPU-time medians across five
repetitions, with 844 formal cases and 56 longer rechecks. These results are
specific to the measured workloads and environment.

![End-to-end int append and the N=8 boundary](docs/benchmarks/figures/a-small-append.svg)

[Isolated inline-to-heap growth](docs/benchmarks/figures/c-inline-overflow.svg) ·
[Repeated copy assignment](docs/benchmarks/figures/d-copy-assignment.svg)

| Workload | Measured CPU medians |
| --- | --- |
| Append 4 `int`, full lifetime | Vector **25.98 ns**, SmallVector **4.96 ns** (5.24×), LLVM **3.95 ns** |
| Append 64 `int` to Vector, full lifetime | Natural **70.58 ns**, reserved **30.73 ns** (43.5% of natural time) |
| Copy assign 64 `int` into a warmed target | SmallVector **12.06 ns**, LLVM **3.20 ns** |
| Sequential subscript scan of 4,096 `uint64_t` values | All four approximately **0.098–0.100 ns/element** |

[Full performance report](docs/benchmarks/README.md) ·
[Methodology](docs/benchmarks/methodology.md) ·
[Figures](docs/benchmarks/figures/) ·
[Raw and summarized data](docs/benchmarks/baseline/README.md)

### Run the container benchmark

Benchmark builds require an LLVM development installation with its CMake config
and support library, a C compiler for LLVM's dependency checks, and Google
Benchmark 1.9 or newer. The baseline was measured using LLVM 23.1.5 and Google
Benchmark 1.9.4. Python 3 runs the measurement and report workflow on Linux.
`taskset`, `perf`, `nm`, and `objdump` enable affinity, hardware counters, and
code inspection when available.

```sh
cmake -S . -B build/benchmarks-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=OFF -DMYCPPCONTAINER_ENABLE_BENCHMARKS=ON
cmake --build build/benchmarks-release --target container_lab_benchmarks --parallel 2
build/benchmarks-release/benchmarks/container_lab_benchmarks --benchmark_list_tests
```

Pass `-DLLVM_DIR=...` or `-Dbenchmark_DIR=...` for nonstandard installations.
To allow CMake to download the pinned Google Benchmark v1.9.4 archive, pass
`-DMYCPPCONTAINER_FETCH_BENCHMARK=ON`. The runner's `--fetch-benchmark` option
enables the same fallback, and `--benchmark-archive` accepts a local copy with
the same checksum. Benchmark dependencies are scoped to the optional target.

```sh
python3 benchmarks/scripts/run_baseline.py \
  --result-dir benchmarks/results/baseline-repeat
```

Add `--fetch-benchmark` if Google Benchmark is absent. The runner discovers an
allowed CPU or uses `--cpu`, validates the fixtures, runs a smoke test, and
collects at least five repetitions. `--filter` selects a subset, `--no-perf`
skips hardware counters, and `--validation-dir` attaches current correctness
logs from `debug`, `release`, and `sanitized` build subdirectories. Run the
correctness configurations above before recording a new baseline.

The default output is `benchmarks/results/baseline/`. Use a fresh directory
for each run. The runner writes raw JSON, CSV summaries, a methodology note,
an analysis report, `CHAT_HANDOFF.md`, and an uploadable ZIP. These results
apply to the measured configuration. The methodology describes storage-mode
comparisons, inferred heap-growth events, and process-wide `perf` counters.
See the [benchmark runner](benchmarks/scripts/run_baseline.py) and
[plotting instructions](docs/benchmarks/README.md#reproduction).

### Allocator benchmark

The allocator study ran **352 cases** with five independent process
measurements each, followed by 23 five-run rechecks. All 1,875 run records and
292,000 operation-level latency samples are available. Measurements use one
i9-14900HX P-core under Linux with GCC 16.2.1, Release C++20, and Google
Benchmark 1.9.4.

| Workload | Measured medians |
| --- | --- |
| 64 B Blocks, 4,096 per LIFO batch | Growable **2.63 ns/pair**, `new/delete` **17.38**, PMR Pool **14.13** |
| 64 B ObjectPool immediate reuse, recheck | ObjectPool **1.197 ns/pair**, manual FixedBlockPool **1.203** |
| Mixed size and alignment, allocation only | ArenaAllocator **3.95 ns/allocation**, monotonic resource **1.86** |
| 4 MiB reserved pool with Pre-touch | First allocation and write fell from **8.60 to 2.62 ns/Block** in the recheck. Full lifetime rose from **0.652 to 0.770 ms** in the formal runs. |

![Pre-touch and full batch lifetime by preparation strategy](docs/benchmarks/allocator/figures/pretouch-lifetime.svg)

Fixed-size reuse benefits from a narrower storage contract and favorable
return order. Arena rankings depend on request composition. The Pre-touch
diagnostics locate page faults in the preparation, refill, or first-write
phase and show the cost of touching unused pages. The report distinguishes
normalized batch measurements from single-operation latency.
[Full allocator report](docs/benchmarks/allocator/report.md) ·
[Reproduction](docs/benchmarks/allocator/reproduce.md) ·
[Data and raw evidence](docs/benchmarks/allocator/data/README.md)

## Roadmap

- **MyCppContainer is complete at its current scope.** Vector, UniquePtr,
  SmallVector, FixedBlockPool, ObjectPool, ArenaAllocator, and both benchmark
  studies are complete. SharedPtr and further general-purpose STL container
  work remain outside this project.
- **MyCppAllocator is planned as a separate project.** Migrate FixedBlockPool,
  ObjectPool, and ArenaAllocator. Evaluate the SmallVector dependency,
  bit-mask alignment, and optional Pre-touch. Study size classes,
  SegregatedPoolAllocator, and PMR/STL adapters before exploring thread-local
  caches, multithreaded allocation, cache locality, and NUMA. Use mature
  allocators such as tcmalloc and mimalloc for study and comparison.

## References

The repository sources define the behavior documented here:

- [Vector implementation](include/mycppcontainer/vector.hpp)
- [UniquePtr implementation and factory](include/mycppcontainer/unique_ptr.hpp)
- [UniquePtr behavioral specifications and regression tests](tests/test_unique_ptr.cpp)
- [Behavioral specifications and regression tests](tests/test_vector.cpp)
- [SmallVector implementation](include/mycppcontainer/small_vector.hpp)
- [FixedBlockPool implementation](include/mycppcontainer/fixed_block_pool.hpp)
- [ObjectPool implementation](include/mycppcontainer/object_pool.hpp)
- [ArenaAllocator implementation](include/mycppcontainer/arena_allocator.hpp)
- [LLVM SmallVector reference implementation](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/ADT/SmallVector.h)
- [CMake target configuration](CMakeLists.txt)
- [Catch2 and CTest integration](tests/CMakeLists.txt)
