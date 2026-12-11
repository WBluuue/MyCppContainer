# MyCppContainer benchmark methodology

[English](methodology.md) | [简体中文](methodology.zh-CN.md)

## Build and sampling

The four implementations use the same C++20 benchmark translation units,
Release flags and machine. LLVM's installed binary library may have been built
with different options. Sanitized fixture checks and instrumented object counts
are separate from timing. The package fallback pins Google Benchmark v1.9.4 and
checks its archive hash. CMake configuration and the linked library are recorded
in the [environment record](data/environment.txt).

The runner validates every named workload and performs an all-family smoke
sample first. It random-interleaves the formal workload repetitions after a
warmup. Use CPU-time medians for comparisons and review wall time and CV for
noise. The raw JSON stores per-repetition timing and iteration counts plus
Google Benchmark aggregates. Summary time is converted to ns and divided by
the number of operations in each timed iteration. The report uses sample
standard deviation. The recheck runs in a separate process with longer samples
and has its own JSON/CSV. Possible environmental noise includes SMT activity,
frequency scaling, thermal drift, scheduler activity and allocator history.

## Timed operations

| Group | Within the measured interval |
|---|---|
| Empty lifetime, natural append, reserved append | Full lifetime and, when requested, reserve. String buffers and pointee allocations are included. |
| Spare-capacity append | Append only. Reserve and destruction occur in paused timing regions. |
| Reuse | Clear the existing live range and refill. Capacity setup is outside timing. |
| Single append / explicit reserve growth | Only the specified operation. 16 independently prepared fixtures per iteration. |
| No-op reserve | 16 identical capacity-preserving requests per iteration. |
| Copy/move construction and assignment | Construction or assignment on 16 independent fixtures. Assignment includes cleanup performed by the operator. Fixture construction and final destruction are excluded. |
| Repeated copy assignment | A warmed target and unchanged source. First assignment is excluded. |
| Access | Traverse and accumulate deterministic u64 values. Random order uses a fixed shuffled permutation prepared outside timing. |
| Density | Visit container objects, read each size and sum their elements. Setup and teardown are excluded. |

Each isolated growth fixture starts at the recorded full capacity. Move
fixtures construct a fresh source and target for every measured operation.
Any separate old-target deallocation performed by assignment is inside the
assignment scope. Short isolated operations retain escape/barrier and timer
overhead. Sub-ns results are flagged as near the timing floor. For exact
storage-mode comparisons the CSV keeps source/target modes and separates single
append across inline and heap storage. For end-to-end comparisons, family-
appropriate storage is part of the workload. Comparing a heap-only container
against an SBO container at the same N-labelled logical workload can include
a difference in the storage strategy and allocation work.

In fixed-budget density runs the contiguous array of container objects is
approximately 1 MiB. External buffers, allocator metadata and alignment gaps
outside that array are additional. Use ns/object when object counts differ.
A single sweep operates on reused data and characterizes steady-state access
patterns. It does not simulate a cold cache, and object layout alone cannot
establish a cache effect.

## Counts and profiling

Inspection of `capacity()`, addresses and modes, plus instrumented non-atomic
operation counts, occurs in a separate validation run. `inferred_heap_growth_events`
records capacity changes ending on the heap. This bounds the scope to container
storage acquisition/growth and does not count malloc/realloc/free or new/delete
calls. A changed heap address during reserve may be libc realloc, and a retained
address can also be a successful in-place realloc. Pointer identity evidence
for heap takeover is separated from element operations. Diagnostic tests do not
attempt allocator interposition or attribute allocation calls from std::string
or unique_ptr. A Probe's throwing move signature changes overload selection.
The Probe bodies do not inject an exception, so LLVM's throwing paths are not
part of this workload.

`perf stat` groups use the chosen CPU PMU and separate process runs. Counters
cover application initialization, calibration, untimed setup and measured work.
The same filter is run three times per group. Cross-process count comparisons
can reflect different iteration limits and setup work. No PMU/op values are
derived from these totals. Assembly probes provide stable symbols for similar
loops and append entry points, independent of the exact machine code shape of
every registered benchmark.
