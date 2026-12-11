# Benchmark reorganization validation

This validation started from `9997b20a2886a0364f5b7cebb6c39d9d4309f599`,
the merge of allocator study PR #5. The original timing samples remain the
basis for the two studies. Short timed runs below verify the relocated tools.

| Check | Observed result |
| --- | --- |
| Fresh Ninja Debug, Release, and ASan + UBSan builds, both benchmarks disabled | Built all targets in each tree |
| Full CTest in Debug, Release, and ASan + UBSan with leak detection | 288/288 in each configuration |
| Fresh Release Benchmark builds | Container-only, Allocator-only, and both suites together |
| Registration before and after the move | 844 Container and 352 Allocator names matched in registration order |
| Full dry runs | 844/844 Container and 352/352 Allocator JSON records, without case errors |
| Normal timed JSON smoke | 5 Container and 10 Allocator cases, including LLVM and both Pre-touch arms |
| Allocator diagnostics | Fixture validation, Pool and Arena memory statistics, mmap phase CSVs with Pre-touch off/on, and 128 clock plus 128 Chunk-growth latency samples |
| Container Runner | 50-case smoke, five samples for one filtered LLVM case, verified CSV, and a ZIP with SHA-256 |
| Allocator Runner | One filtered case with JSON, log, manifest, and checkpoint. Repeating the command reused the existing JSON |
| Container replay | 844 formal and 56 recheck rows identical to the published CSV cells (4,220 and 280 samples) |
| Allocator replay | All 19 published tables match by CSV cell, including 1,760 formal and 115 recheck records and statistics for 292,000 latency samples |
| Plotting | 9 Container SVGs and 23 Allocator PNG/SVG pairs regenerated, with matching published filenames |
| Packaging | Container data replay ZIP with 21 entries and Allocator handoff ZIP with 6,216 entries passed ZIP integrity and SHA-256 checks |
| Protected inputs | 8 headers, 12 test files, both sets of C++ benchmark fixtures, published data and figures, and both baseline tags match the starting revision |

GCC 16.2.1 Release emitted the two historical `-Warray-bounds` diagnostics
through the SmallVector `NoDefault` test. Debug, ASan/UBSan, and the benchmark
builds had zero warnings. The sanitized CTest run reported no diagnostics.
The allocator handoff packager was exercised with the original local
preflight, executable, and raw samples in a copied historical checkout.
The published ZIP is sufficient for analysis and plotting. The local handoff
also includes the original executable identity, source snapshot, and
preflight needed for the strict handoff packaging workflow.

## Correctness builds

The validation ran these from the repository root. Run the profile block
for `debug Debug OFF`, `release Release OFF`, and `sanitized Debug ON`.
Catch2 discovery used the build directory as its temporary directory. The
full leak-detection run used an execution environment that permits
LeakSanitizer's process tracing.

```sh
audit="$PWD/build/benchmark-refactor"
profile=debug
type=Debug
sanitize=OFF
dir="$audit/$profile"
mkdir -p "$dir"
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE="$type" -DBUILD_TESTING=ON \
  -DMYCPPCONTAINER_ENABLE_BENCHMARKS=OFF -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=OFF \
  -DMYCPPCONTAINER_ENABLE_SANITIZERS="$sanitize" -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
env TMPDIR="$dir" XDG_RUNTIME_DIR="$dir" ASAN_OPTIONS=detect_leaks=0 \
  cmake --build "$dir" --parallel 2

# Debug and Release
ctest --test-dir "$dir" --output-on-failure --no-tests=error

# Sanitized profile
env TMPDIR="$dir" XDG_RUNTIME_DIR="$dir" ASAN_OPTIONS=detect_leaks=1 \
  UBSAN_OPTIONS=halt_on_error=1 ctest --test-dir "$dir" --output-on-failure --no-tests=error
```

## Benchmark builds and runtime checks

The loop built three clean trees with the existing local Google Benchmark
1.9.4 archive. The Container target compiled and linked against LLVM 23.1.5.

```sh
audit="$PWD/build/benchmark-refactor"
archive="$PWD/build/benchmark-deps/benchmark-v1.9.4.tar.gz"
for suite in container allocator both; do
  container=OFF
  allocator=OFF
  [ "$suite" = allocator ] || container=ON
  [ "$suite" = container ] || allocator=ON
  dir="$audit/$suite"
  cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -DMYCPPCONTAINER_ENABLE_BENCHMARKS="$container" \
    -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS="$allocator" \
    -DMYCPPCONTAINER_FETCH_BENCHMARK=ON -DMYCPPCONTAINER_BENCHMARK_ARCHIVE="$archive" \
    -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic" -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
  cmake --build "$dir" --parallel 2
done

out="$audit/runtime"
mkdir -p "$out/container-fixtures"
c="$audit/both/benchmarks/container/container_lab_benchmarks"
a="$audit/both/benchmarks/allocator/allocator_benchmarks"
d="$audit/both/benchmarks/allocator/allocator_diagnostics"
"$c" --benchmark_list_tests > "$out/container.cases"
"$a" --benchmark_list_tests > "$out/allocator.cases"
"$c" --validate "$out/container-fixtures"
"$d" --validate
"$c" --benchmark_dry_run --benchmark_out="$out/container-dry.json" --benchmark_out_format=json
"$a" --benchmark_dry_run --benchmark_out="$out/allocator-dry.json" --benchmark_out_format=json

cf='^(B/append_all/small/int/N8/n(4/none|64/exact_request)//|B/append_all/llvm/int/N8/n4/none//|C/append_one/small/int/N8/n8/full/inline/|D/copy_assign/small/int/N8/n4/sufficient/inline/inline)$'
af='^(F/(batch|fresh|reserved)/grow/64/16/256/4096/lifo|O/immediate/object/trivial64/64/8/256|C/meta_append/small/5|A/allocate/arena/fixed/4096/4096/64|A/reclaim_(reset|release)/arena/fixed/16/4096/64|P/first_write/reserve_(off|on)/64/65536/65536/1024/growable)$'
"$c" --benchmark_filter="$cf" --benchmark_min_time=0.002s \
  --benchmark_out="$out/container-timed.json" --benchmark_out_format=json
"$a" --benchmark_filter="$af" --benchmark_min_time=0.002s \
  --benchmark_out="$out/allocator-timed.json" --benchmark_out_format=json

"$d" --pool-memory 64 16 256 257 reserve > "$out/pool-memory.csv"
"$d" --arena-memory mixed_align 4096 32 > "$out/arena-memory.csv"
"$d" --prefault off reserve mmap 1024 512 64 > "$out/prefault-off.csv"
"$d" --prefault on reserve mmap 1024 512 64 > "$out/prefault-on.csv"
"$d" --tail clock 128 > "$out/tail-clock.csv"
"$d" --tail growth_chunk_4096 128 > "$out/tail-growth.csv"
```

## Runner and replay checks

Both Runner entry points passed `--help`. They also ran from a directory
outside the source tree with absolute script paths and paths relative to
the caller. These are the equivalent invocations from the repository root:

```sh
audit="$PWD/build/benchmark-refactor"
cpu=$(python3 -c 'import os; print(min(os.sched_getaffinity(0)))')
python3 benchmarks/container/scripts/run_baseline.py --build-dir "$audit/container" \
  --result-dir "$audit/runners/container" --benchmark-archive build/benchmark-deps/benchmark-v1.9.4.tar.gz \
  --filter '^B/append_all/llvm/int/N8/n4/none//$' --min-time 0.002 --warmup 0 --no-recheck --no-perf
python3 benchmarks/allocator/scripts/run_allocators.py --build "$audit/allocator" \
  --output "$audit/runners/allocator" --cpu "$cpu" --repeat 1 --min-time 0.002 \
  --filter '^F/batch/grow/64/16/256/4096/lifo$' formal
```

The Container replay used the published raw files and the Allocator replay
used the public evidence ZIP. Both figure suites used Matplotlib 3.10.8.
[Container replay and packaging](container/README.md#replay-the-published-data) ·
[Allocator analysis and packaging](allocator/README.md#reproduction)
