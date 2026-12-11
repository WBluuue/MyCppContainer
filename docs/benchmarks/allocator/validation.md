# Publication validation

The publication rechecked the matched allocator baseline and the benchmark
fixtures. Timing samples come from the original study.

| Check | Result |
| --- | --- |
| Debug full CTest | 288/288, zero compiler warnings |
| Release full CTest | 288/288, two historical `SmallVector<NoDefault>` `-Warray-bounds` diagnostics |
| Debug ASan + UBSan and LeakSanitizer full CTest | 288/288, zero compiler warnings and no sanitizer diagnostics |
| Allocator Release build and fixture validation | Passed, zero compiler warnings |
| Allocator Release dry-run | 352/352 cases |
| Container Release build and fixture validation | Passed, zero compiler warnings |
| Container Release dry-run | 844/844 cases |
| Public archive analysis | All 19 CSV tables and 23 PNG/SVG pairs reproduced, with line endings, SVG trailing whitespace, and regenerated creation dates accounted for |
| Core source and test hashes | 8 headers and 12 test files match the measured worktree and tagged baseline |

The two Release warnings come from the existing `NoDefault` SmallVector
instantiation. The publication retains the accepted container and allocator
implementations and tests. The [public data archive](data/README.md) includes
the original instrumented allocator smoke and study logs. Smoke runs test
fixture behavior and registration.

## Build and test commands

The publication used fresh Ninja build directories on Linux with GCC 16.2.1.
Run the first block for both `debug Debug` and `release Release`. The
actual build used the configuration's directory for `TMPDIR` and
`XDG_RUNTIME_DIR` during Catch2 discovery.

```sh
profile=debug
type=Debug
dir=build/final-publication/$profile
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE="$type" \
  -DBUILD_TESTING=ON -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
env TMPDIR="$PWD/$dir" XDG_RUNTIME_DIR="$PWD/$dir" ASAN_OPTIONS=detect_leaks=0 \
  cmake --build "$dir" --parallel 2
ctest --test-dir "$dir" --output-on-failure --no-tests=error

dir=build/final-publication/sanitized
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DMYCPPCONTAINER_ENABLE_SANITIZERS=ON -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"
env TMPDIR="$PWD/$dir" XDG_RUNTIME_DIR="$PWD/$dir" ASAN_OPTIONS=detect_leaks=0 \
  cmake --build "$dir" --parallel 2
env TMPDIR="$PWD/$dir" XDG_RUNTIME_DIR="$PWD/$dir" \
  ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 \
  ctest --test-dir "$dir" --output-on-failure --no-tests=error
```

## Benchmark fixture checks

The commands in this section record the original publication checkout and its
executable paths. For the current layout, see the [reorganization validation](../organization-validation.md).

The Release builds used the local pinned Google Benchmark 1.9.4 archive
and LLVM 23.1.5 for the separate container target. Configure the allocator
and container builds independently.

```sh
archive="$PWD/build/benchmark-deps/benchmark-v1.9.4.tar.gz"
for suite in allocator container; do
  dir=build/final-publication/$suite
  option=MYCPPCONTAINER_ENABLE_BENCHMARKS
  if [ "$suite" = allocator ]; then
    option=MYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS
  fi
  cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -D"$option"=ON -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic" \
    -DMYCPPCONTAINER_FETCH_BENCHMARK=ON -DMYCPPCONTAINER_BENCHMARK_ARCHIVE="$archive"
  cmake --build "$dir" --parallel 2
done

dir=build/final-publication
"$dir/allocator/benchmarks/allocator/allocator_diagnostics" --validate
"$dir/allocator/benchmarks/allocator/allocator_benchmarks" --benchmark_dry_run \
  --benchmark_out="$dir/allocator-smoke.json" --benchmark_out_format=json
mkdir -p "$dir/container-fixtures"
"$dir/container/benchmarks/container_lab_benchmarks" --validate "$dir/container-fixtures"
"$dir/container/benchmarks/container_lab_benchmarks" --benchmark_dry_run \
  --benchmark_out="$dir/container-smoke.json" --benchmark_out_format=json

git diff --exit-code allocator-baseline -- include tests
git diff --check
```
