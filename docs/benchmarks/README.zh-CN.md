# Benchmark 研究索引

[English](README.md) | [简体中文](README.zh-CN.md)

| 研究 | 范围 | 实验规模 |
| --- | --- | --- |
| 容器 | 对照 `std::vector`、MyCppContainer Vector、MyCppContainer SmallVector 和 LLVM SmallVector | 844 个正式用例及 56 个复测用例，每个用例重复五次 |
| 分配器 | FixedBlockPool、ObjectPool、ArenaAllocator 及语义相近的分配策略 | 352 个正式用例、23 个复测用例和 292,000 个单次操作延迟样本 |

| 研究 | 报告入口 | 实验方法 | 数据与复现 |
| --- | --- | --- | --- |
| 容器 | [English](container/README.md) · [简体中文](container/README.zh-CN.md) | [English](container/methodology.md) · [简体中文](container/methodology.zh-CN.md) | [数据](container/data/README.md) · [图表](container/figures/) · [复现](container/README.zh-CN.md#复现) |
| 分配器 | [English](allocator/README.md) · [简体中文](allocator/README.zh-CN.md) | [English](allocator/methodology.md) · [简体中文](allocator/methodology.zh-CN.md) | [数据](allocator/data/README.md) · [图表](allocator/figures/README.md) · [复现](allocator/README.zh-CN.md#复现) |

[构建和 Runner 入口](../../benchmarks/README.md) ·
[仓库重构验证](organization-validation.md)
