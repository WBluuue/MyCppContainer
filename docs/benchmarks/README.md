# Benchmark studies

[English](README.md) | [简体中文](README.zh-CN.md)

| Study | Scope | Measurement scale |
| --- | --- | --- |
| Container | `std::vector`, MyCppContainer Vector and SmallVector, and LLVM SmallVector | 844 formal cases and 56 rechecks, each with five repetitions |
| Allocator | FixedBlockPool, ObjectPool, ArenaAllocator, and comparable allocation policies | 352 formal cases, 23 rechecks, and 292,000 operation-level latency samples |

| Study | Report | Methodology | Evidence and reproduction |
| --- | --- | --- | --- |
| Container | [English](container/README.md) · [简体中文](container/README.zh-CN.md) | [English](container/methodology.md) · [简体中文](container/methodology.zh-CN.md) | [Data](container/data/README.md) · [Figures](container/figures/) · [Reproduce](container/README.md#reproduction) |
| Allocator | [English](allocator/README.md) · [简体中文](allocator/README.zh-CN.md) | [English](allocator/methodology.md) · [简体中文](allocator/methodology.zh-CN.md) | [Data](allocator/data/README.md) · [Figures](allocator/figures/README.md) · [Reproduce](allocator/README.md#reproduction) |

[Build and runner entry points](../../benchmarks/README.md) ·
[Repository reorganization validation](organization-validation.md)
