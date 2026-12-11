# Allocator benchmark

[English](README.md) | [简体中文](README.zh-CN.md)

This study covers FixedBlockPool, ObjectPool, and ArenaAllocator. It measures
allocation and reuse, Chunk metadata, Arena growth and alignment policies,
page faults, memory utilization, and operation-level tail latency.

The study ran 352 formal cases and 23 longer rechecks, with five independent
process measurements per case in each round. It retains 1,875 Google Benchmark
records and 292,000 single-operation samples. Measured HEAD was
`5f4ddbb07d6c2cb223df1965cec04d8276e38b34`. Its core headers and tests match
`allocator-baseline` at `7e57e86e19e1c033151b78bf51cd926a5f2a9ccf`.
The benchmark worktree was built before its publication commits.

- [Full report in Chinese](report.md)
- [Workloads and measurement boundaries](methodology.md)
- [Hardware, software, and compiler configuration](environment.md)
- [Figures and CSV sources](figures/README.md)
- [Case manifest, statistics, and raw archive](data/README.md)
- [Build and reproduction instructions](reproduce.md)
- [Limitations](limitations.md) and [publication validation](validation.md)

[Benchmark index](../README.md) · [Container benchmark study](../container/README.md)
