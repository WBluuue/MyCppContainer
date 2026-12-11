# Reproduce the container study

Build with a C++20 compiler, CMake, Ninja, Google Benchmark 1.9+, and an
installed LLVM CMake package. Run commands below from the repository root.
Python script paths may also be invoked from other working directories.
Relative arguments are resolved from the caller's directory.
[Build guide](../../../benchmarks/container/README.md) · [Methodology](methodology.md)

## Replay the published data

The public inputs are the redacted, extracted data in `data/`, including
all per-repetition JSON. The original unredacted ZIP remains local. The
following commands produce summaries and a new ZIP from a temporary copy:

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

## Rerun and redraw

The Runner defaults to five repetitions and performs a fixture check and a
four-container smoke first. Use a new output directory. The pinned release
can be fetched with `--fetch-benchmark` or read from a local file with
`--benchmark-archive PATH`. Use `--llvm-dir` and `--benchmark-dir` for
nonstandard installations.

```sh
python3 benchmarks/container/scripts/run_baseline.py --fetch-benchmark \
  --result-dir benchmarks/container/results/baseline-repeat
python3 benchmarks/container/scripts/verify_results.py benchmarks/container/results/baseline-repeat

python3 -m venv build/benchmark-plot-venv
build/benchmark-plot-venv/bin/python -m pip install 'matplotlib==3.10.8'
build/benchmark-plot-venv/bin/python benchmarks/container/scripts/plot_results.py \
  --input-dir docs/benchmarks/container/data \
  --output-dir benchmarks/container/results/figures
```

For a short focused run, add `--filter '^B/append_all/.*int/N[08]/n9/none'`
and `--no-recheck --no-perf`. Set `--cpu N` to an allowed logical CPU as
needed. Plotting expects the complete data for its figure suite. See the
[historical inputs and source verification](data/README.md).
