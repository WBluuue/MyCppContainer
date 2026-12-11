# Allocator Benchmark

[English](README.md) | [简体中文](README.zh-CN.md)

本研究覆盖 FixedBlockPool、ObjectPool 和 ArenaAllocator。实验测量分配与复用、
Chunk 元数据、Arena 增长和对齐策略、Page Fault（缺页异常）、内存利用率，以及
单次操作的 Tail Latency（尾延迟）。

研究包含 352 个正式用例和 23 个延长采样的复测用例。每轮每个用例启动五个独立
进程采样，保留 1,875 条 Google Benchmark 结果和 292,000 个单次操作样本。
测量时 HEAD 为 `5f4ddbb07d6c2cb223df1965cec04d8276e38b34`。核心头文件和测试
与 `allocator-baseline` 指向的 `7e57e86e19e1c033151b78bf51cd926a5f2a9ccf` 一致。
Benchmark 源码来自发布提交之前的测量工作树。

- [完整中文报告](report.md)
- [工作负载与计时边界](methodology.zh-CN.md)
- [硬件、软件和编译配置](environment.md)
- [图表与对应 CSV](figures/README.md)
- [用例清单、统计和原始归档](data/README.md)
- [构建、历史数据处理与复现命令](reproduce.md)
- [实验限制](limitations.md) · [发布验证](validation.md)

[Benchmark 总索引](../README.zh-CN.md) · [容器研究](../container/README.zh-CN.md)
