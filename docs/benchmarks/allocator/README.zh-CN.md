# 分配器 Benchmark

[English](README.md) | [简体中文](README.zh-CN.md)

[Benchmark 总索引](../README.zh-CN.md) · [实验方法](methodology.zh-CN.md) ·
[数据与来源](data/README.md) · [图表索引](figures/README.md)

## 摘要

本研究在单线程下比较固定块复用、类型化对象生命周期管理、Chunk 所有权和 Arena 分配策略。
共有 **352 个正式用例、1,760 次独立进程运行**，**23 个复测用例、115 次运行**，
以及 **292,000 个单次操作延迟样本**。全部 **1,875 条** Google Benchmark 运行记录均已保存。
[用例清单](data/MANIFEST.csv)

| 用例组 | 正式用例数 |
| --- | ---: |
| FixedBlockPool | 81 |
| ObjectPool | 24 |
| Chunk 管理 | 75 |
| ArenaAllocator | 100 |
| Arena 策略变体 | 20 |
| Pre-touch | 52 |

- 64 B LIFO 批量场景中，FixedBlockPool 的分配与归还耗时低于直接 new/delete 和 PMR Pool。
  随机归还增加了该池的耗时。
- 64 B ObjectPool 复测与手动管理对象生命周期接近。内联 Chunk 描述符避免了初期元数据堆分配，
  端到端 Pool 性能仍随工作负载变化。
- 普通混合对齐轨迹中 monotonic 更快，部分含 64 KiB 请求的混合轨迹中 Arena 更快。
  增长和回收策略会改变保留的存储量。
- Pre-touch（预触碰）把缺页转移到准备或 refill 阶段。首次写入更快时，完整生命周期仍可能更慢，
  RSS 也可能更高。

## 实验环境

| 项目 | 记录值 |
| --- | --- |
| CPU | Intel Core i9-14900HX，x86-64 |
| 亲和性与 SMT | 单线程，通过 `taskset` 绑定到 P 核逻辑 CPU 2。CPU 3 共享同一物理核心 |
| 所用核心的缓存 | 48 KiB L1D、2 MiB L2、36 MiB 共享 L3 |
| 系统与内核 | Arch Linux，Linux 6.18.64-1-lts |
| 编译器与标准库 | GCC 16.2.1、C++20、libstdc++、glibc 2.44 |
| Benchmark 与构建 | Google Benchmark 1.9.4，Release `-O3 -DNDEBUG -Wall -Wextra -Wpedantic` |
| 页大小与 THP | 4,096 B，Transparent Huge Pages 记录为 `always` |
| 调频策略 | `powersave` |
| 测量 HEAD | `5f4ddbb07d6c2cb223df1965cec04d8276e38b34`，加当时工作树中的 Benchmark 源码 |
| 正确性基线 | `allocator-baseline` 指向 `7e57e86e19e1c033151b78bf51cd926a5f2a9ccf` |

测量使用的核心头文件和正确性测试与标签一致。源码清单记录了测量工作树中实际使用的文件。
[原始环境及编译命令](data/environment.md) · [测量源码哈希](data/measured-source.sha256)

## 对照分配器

| API 或对照 | 测量范围 |
| --- | --- |
| FixedBlockPool | Fixed 与 Growable 策略、逐 Block 归还、reserve 和批量回收 |
| ObjectPool 与手动 FixedBlockPool | 相同的对象构造、观测与销毁 |
| 标准库与 PMR 对照 | 语义相近的请求下，对比直接 `operator new/delete`、PMR new/delete 和 `std::pmr::unsynchronized_pool_resource` |
| Chunk 所有权对照 | `std::vector`、`SmallVector<…, 4>` 和侵入式 Chunk 链表 |
| ArenaAllocator 与 PMR Arena | 对比普通及 Large Slab 与 `std::pmr::monotonic_buffer_resource`，后者使用动态存储或调用者提供的缓冲区 |
| Arena 与页面对照 | 对齐算术、请求路由、固定或几何增长、Reset 或 Release，以及 reserve 和 Pre-touch 的四种组合 |

## 实验方法

固定种子确定访问轨迹，并在五次重复中逐次打乱用例顺序。每个正式样本是一个进程报告的运行均值。
CPU 时间中位数和最小至最大误差条均基于这五次运行均值。CSV 还保留挂钟时间、迭代数、吞吐、
样本标准差和 CV。正式与复测的最短采样时间分别为 0.02 s 和 0.08 s。定长的首次分配与 refill
用例执行 256 批以控制计时外准备工作。`ops_per_batch` 定义归一化分母。逻辑字节数表示请求量。
尾延迟有独立的单次计时边界。
[实验方法](methodology.zh-CN.md) · [汇总](data/summary.csv) · [逐次数据](data/all_cases.csv)

## FixedBlockPool

已准备好的池使用 64 B Block、16 B 对齐和 256 Blocks/Chunk。Immediate 归还刚取得的 Block。
Batch 有 4,096 个 Block，归还顺序提前生成。Churn 保持 4,096 个活跃 Block，每次替换一个。
在可比用例中，通用分配器使用相同请求大小和归还顺序。

![固定块复用](figures/fixed-reuse.svg)

| 实现 | Immediate ns/pair | LIFO Batch ns/pair | Churn ns/replace |
| --- | ---: | ---: | ---: |
| new/delete | 6.207 | 17.384 | 6.594 |
| PMR new/delete | 10.125 | 21.649 | 10.600 |
| PMR Pool | 14.746 | 14.132 | 31.453 |
| Fixed | 0.461 | 2.698 | 1.835 |
| Growable | 0.459 | 2.631 | 1.810 |

以对照耗时除以 Growable 耗时，LIFO 批次的比值相对 new/delete 为 **6.61×**，相对 PMR Pool 为
**5.37×**。Growable Immediate 复测为 **0.432 ns/pair**，是内联后的批内均值。归还相同地址使
编译器可以折叠部分互相抵消的状态更新。noinline 探针和单次操作计时采用不同边界。libc 缓存、地址
分布和可内联性均可能影响通用分配器的相对结果。

![LIFO、FIFO 和随机归还](figures/fixed-order.svg)

Growable 的 LIFO、FIFO 和随机归还中位数为 **2.63**、**2.97** 和 **4.88 ns/pair**。
归还顺序同时改变归还阶段的访存和下一轮空闲链表布局。实验未单独分离 cache、TLB 与指针依赖的成本。

![各 Chunk 大小下的 Reserve 与 Grow](figures/fixed-reserve.svg)

| Blocks/Chunk | Grow ns/alloc | Reserve 后 ns/alloc |
| ---: | ---: | ---: |
| 64 | 4.59 | 0.68 |
| 256 | 0.98 | 0.66 |
| 1,024 | 0.99 | 0.67 |
| 4,096 | 0.57 | 0.58 |

两组均使用 Growable。分配阶段排除准备和归还。4,096 个 Block 正好能放入一个 4,096-Block Chunk，
此时差异处于短测波动范围。单独的 reserve 成本记录于数据文件。Bulk Release 依整批计时，保留存储回收
语义上的差异。[固定块结果与独立 reserve 准备成本](data/fixed_block_pool.csv)

## ObjectPool

各组使用相同的 T、对齐、初始化、可观测写入与析构。实验比较 Immediate、Batch、随机销毁和 Churn，
覆盖 16/64/256 B 普通形状及 64 B 过度对齐形状。非平凡对象的操作局限于对象自身，无额外堆分配。

![ObjectPool 与手动对象生命周期](figures/object.svg)

64 B Immediate 正式中位数分别为 new/delete **6.97 ns/pair**、PMR Pool **14.91**、手动 FixedBlockPool
**1.204**、ObjectPool **1.171**。手动与 ObjectPool 复测为 **1.203** 和 **1.197 ns/pair**。
非平凡 Churn 正式测量约为 **3.39** 和 **3.22 ns/replace**。noinline 诊断的过程摊销指令数为
**82.64** 和 **85.64 instructions/pair**。这些热态用例中未观察到具决定性的封装时间开销。
构造失败回滚由独立的正确性测试覆盖。
[计时 CSV](data/object_pool.csv) · [ObjectPool 探针](data/assembly/probe_object_create.txt) ·
[手动探针](data/assembly/probe_manual_create.txt)

## Chunk 管理

三种参考 Pool 使用相同的 64 B Block、16 B 对齐、Blocks/Chunk、Bump Pointer 和 LIFO 空闲链表。
侵入式变体将头部与 payload 合入一次 PMR 请求。连续存储变体持有 `PoolChunk` 描述符。纯元数据实验
使用大小、对齐匹配的代理。合成节点的创建每个描述符计入一次堆申请。遍历读取已建好的描述符。

![Pool 对象与元数据体积](figures/chunk-density-layout.svg)

| 参考布局 | Pool 对象 B | 4 个 Chunk 的堆元数据 B | 5 个 Chunk 的堆元数据 B | 4→5 估算申请次数 | 每 Chunk 合并开销 B |
| --- | ---: | ---: | ---: | --- | ---: |
| vector | 64 | 160 | 320 | 3→4 | 0 |
| SmallVector<…, 4> | 224 | 0 | 320 | 0→1 | 0 |
| intrusive | 48 | 0 | 0 | 0→0 | 32 |

SmallVector 内联四个描述符，使参考 Pool 对象增加 160 B。容量变化用于推算 PMR 之外的独立描述符分配。
侵入式开销包括头部与 padding，例如 1,024 B payload 的上游请求为 1,056 B。第 4/5 次代理追加
约为 275/279 ns，计时边界开销与此相近。容量模型和每批构建、销毁 32 个结构的独立阶段提供了其他证据。
[边界图](figures/chunk-boundary.svg) · [布局模型](data/chunk_layout.csv) ·
[元数据生命周期](data/metadata_phases.csv)

![遍历已构造的描述符](figures/chunk-traversal.svg)

| 参考布局 | 64 Chunks fresh ns/alloc | 64 Chunks warm ns/pair | 1,024 描述符 ns/visit |
| --- | ---: | ---: | ---: |
| vector | 4.297 | 3.635 | 0.201 |
| SmallVector | 4.116 | 4.785 | 0.192 |
| intrusive | 5.143 | 3.718 | 0.958 |

连续布局的纯遍历耗时约为链表的五分之一。常规分配和回收快路径绕过 Chunk 元数据，端到端差距较小。
64 个 Pool 的密度用例中，vector/intrusive 的正式 CV 约为 27%/80%，复测约为 51%/61%，
因此密度结果仍无法可靠排名。
[端到端图](figures/chunk-end-to-end.svg) · [Chunk 计时](data/chunk_management.csv)

## ArenaAllocator

### 分配性能

各组使用相同的请求轨迹和指针数组。Allocation-only 将回收放在计时外。Full Lifetime 计入构造、
分配、每笔首次写一字节及回收。提供给 monotonic 的缓冲区在全生命周期的计时区间内准备。

![按请求轨迹比较 Arena 分配](figures/arena-batches.svg)

| 轨迹 | 批次 | Arena ns/alloc | monotonic ns/alloc | new ns/alloc | PMR new ns/alloc |
| --- | ---: | ---: | ---: | ---: | ---: |
| 固定 64 B | 4,096 | 2.50 | 1.94 | 27.18 | 18.93 |
| 混合大小与对齐 | 4,096 | 3.95 | 1.86 | 76.72 | 39.51 |
| 标记 1% 请求为 64 KiB | 256 | 10.42 | 12.78 | 37.93 | 17.76 |
| 标记 5% 请求为 64 KiB | 256 | 14.70 | 27.95 | 75.38 | 42.46 |
| 标记 1% 请求为 1 MiB | 256 | 20.59 | 15.20 | 43.56 | 32.24 |

5% 一行始于 4,096 B Slab，从索引 0 开始每 20 项标记一次，共 13 项请求 64 KiB，其余请求
64 B。monotonic 复测中位数为 **27.06 ns/alloc**，CV 从约 27.7% 降至 3.5%。普通混合与
1 MiB 轨迹中 monotonic 更快，部分 64 KiB 混合轨迹中 Arena 更快。资源增长与上游行为都是可能因素。
[完整计时，含调用者缓冲区对照](data/arena_allocator.csv)

### 对齐

Modulo 和 Bit-mask 实验变体共用所有权、参数检查和容量逻辑。

![运行期与常量对齐算术](figures/arena-alignment.svg)

运行期混合对齐下，Modulo/Bit-mask 为 **3.83/2.11 ns/alloc**。常量对齐为 **1.70/1.65
ns/alloc**。运行期探针分别生成 `div` 与 `and`，常量 64 的两组均使用 `and`。
[Arena 变体](data/arena_variants.csv) · [汇编探针](data/assembly/)

### 增长策略

![固定与几何 Slab 增长](figures/arena-growth.svg)

固定请求轨迹中，每笔请求都能容纳在初始 Slab，增长策略与 Large 分配路由因此可以独立对照。
初始 4,096 B、512 项请求中，倍增/固定策略约为 **2.73/2.86 ns/alloc**，差异接近波动。
更明显的是上游调用次数和持有字节数。

Large-first 与 Bump-first 的分配语义相同。固定、1% 和 5% 轨迹的中位数依次为
**2.63/2.59**、**13.40/12.74**、**24.33/24.92 ns/alloc**，5% 复测为 **24.62/25.24**。
最后一组的差异较小，方向随轨迹而变。独立的动态阈值诊断使用 4,096 B 初始 Slab 和 512 项请求，
标记 1% 和 5% 的两条轨迹中实际 Large 请求分别为 **5** 和 **24**。路由取决于每笔请求当时的阈值。
[路由顺序对照图](figures/arena-order.svg) · [策略变体](data/arena_variants.csv) ·
[阈值与上游数据](data/arena_memory.csv)

### Reset 与 Release

![按批次比较 Reset 与 Release](figures/arena-reclaim.svg)

每个请求 64 B，16、64、256 和 4,096 项请求覆盖首个 Slab 与多个 Slab 的工作区间。
16 项请求的周期中位数，Reset 为 **2.15**，Release 为 **3.47 ns/alloc**。4,096 项请求下两者为
**5.11** 和 **7.21 ns/alloc**。独立回收按 ns/batch 计时，另有含 Large 请求的对照。Reset
保留首个普通 Slab。Release 归还 Arena 持有的全部上游存储。[计时 CSV](data/arena_allocator.csv)

## Pre-touch 与缺页异常

四组均使用 Growable FixedBlockPool，只切换提前 reserve 与逐页写入。正式计时使用
`new_delete_resource`。阶段诊断另用新建的匿名 `mmap` 作为独立后端。4 MiB 全工作集使用
64 B Block 和 1,024 Blocks/Chunk。

![分配、首次写入与暖态复用](figures/pretouch-phases.svg)

| 策略 | 分配 ns/Block | 分配加首次写入 ns/Block | 暖态 ns/pair | 完整生命周期 ms/batch |
| --- | ---: | ---: | ---: | ---: |
| Grow OFF | 1.32 | 8.52 | 0.735 | 0.599 |
| Grow ON | 7.77 | 9.28 | 0.765 | 0.650 |
| Reserve OFF | 0.67 | 8.77 | 0.729 | 0.652 |
| Reserve ON | 0.63 | 2.50 | 0.736 | 0.770 |

单独的 reserve 准备成本 OFF/ON 为 **0.038/0.508 ms**。动态增长时，Pre-touch 将开销加到 refill。
Reserve 后首次写入的复测从 **8.60 降至 2.62 ns/Block**，约减少 **69.6%**。正式测量的完整周期
中位数从 **0.652 升至 0.770 ms**，约增加 **18.2%**。暖态结果接近。
[正式及复测计时](data/pretouch.csv)

![mmap 各阶段的轻微缺页数](figures/pretouch-faults.svg)

| 策略 | Reserve | Allocate | 首次写入 |
| --- | ---: | ---: | ---: |
| Grow OFF | 2 | 1 | 1,024 |
| Grow ON | 2 | 1,025 | 0 |
| Reserve OFF | 2 | 0 | 1,024 |
| Reserve ON | 1,026 | 0 | 0 |

这些值是五个独立 mmap 进程的 Minor Fault 中位数。ON 向 1,024 页写入了 1,024 字节。
缺页从首次写入转移至 reserve 或分配阶段。准备与阶段采样仍受进程环境和边界开销影响。
CSV 也保留 Major Fault。[逐进程诊断](data/pretouch_phase_runs.csv)

![部分利用与充分利用时的 RSS](figures/pretouch-rss.svg)

在 new/delete 后端预留 64 MiB 并只使用约 10% 时，首写后 RSS 的 OFF/ON 中位数约为
**12.1/69.8 MiB**。两组均持有 64 MiB 上游存储，活跃 payload 约 6.4 MiB。正式生命周期
中位数在部分利用时约 **1.17/13.96 ms**，在 100% 利用时约 **15.15/17.90 ms**。
操作系统仍可回收页，进程活动历史会影响峰值 RSS。
[全生命周期图](figures/pretouch-lifetime.svg) · [阶段中位数](data/pretouch_phases.csv)

## 内存利用率

CountingMemoryResource 记录请求、归还与累计、当前及峰值字节数。利用率取同一时点的活跃 payload
除以持有的 upstream 字节数。元数据堆估算和进程 RSS 来自不同来源。
[FixedBlockPool 的 stride、未用 Block 与复用统计](data/pool_memory.csv)

![活跃 payload 与 Arena 持有量](figures/memory-arena.svg)

Arena 初始 4,096 B、512 个混合对齐请求的快照中，持有 **126,976 B**，活跃 payload **102,500 B**，
padding **16,253 B**，旧 Slab 尾部 **703 B**，当前 Slab 尾部 **7,520 B**。Reset 保留 **4,096 B**，
Release 将持有量清零。

![两种增长策略的上游请求](figures/growth-memory.svg)

| 初始 Slab B | 增长 | 8,192 个请求的 upstream 调用数 | 持有 B | 未用 B |
| ---: | --- | ---: | ---: | ---: |
| 1,024 | 倍增 | 10 | 1,047,552 | 523,264 |
| 1,024 | 固定 | 512 | 524,288 | 0 |
| 4,096 | 倍增 | 8 | 1,044,480 | 520,192 |
| 4,096 | 固定 | 128 | 524,288 | 0 |
| 16,384 | 倍增 | 6 | 1,032,192 | 507,904 |
| 16,384 | 固定 | 32 | 524,288 | 0 |

以 4 KiB 为初始 Slab、512 KiB 为活跃 payload 时，倍增持有 **1,020 KiB**，利用率约
**50.2%**，固定增长持有 **512 KiB**。该轨迹正好填满固定 Slab，并刚越过一个倍增边界，
利用率差异会随工作集变化。
[利用率](data/memory_utilization.csv) · [Arena 分解](data/arena_memory.csv) · [增长快照](data/growth_memory.csv)

## 尾延迟

`steady_clock` 包围一次操作，保留时钟开销。Growth 从已经用尽的 Chunk 或 Slab 开始采样。
首次写入样本包含分配和写一个字节。Arena Reset 和 Release 从等价的普通及 Large Slab 布局开始。

![单次操作延迟与时钟基线](figures/tail-latency.svg)

| 路径 | 样本数 | P50 ns | P95 ns | P99 ns | P99.9 ns | Max ns |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 时钟 | 20,000 | 10 | 10 | 11 | 11 | 31 |
| FixedBlockPool Free List | 20,000 | 10 | 12 | 12 | 13 | 187 |
| FixedBlockPool Bump | 20,000 | 10 | 13 | 14 | 32 | 5,784 |
| Chunk growth，64 Blocks，OFF | 20,000 | 20 | 21 | 24 | 34 | 557 |
| Chunk growth，64 Blocks，ON | 20,000 | 23 | 27 | 28 | 34 | 568 |
| Chunk growth，4,096 Blocks，OFF | 4,000 | 675 | 935 | 2,994 | 4,357 | 24,223 |
| Reserve 首次写 OFF | 20,000 | 12 | 13 | 13 | 14 | 4,003 |
| Reserve 首次写 ON | 20,000 | 11 | 14 | 16 | 37 | 6,411 |
| Arena 快路径 | 20,000 | 11 | 12 | 12 | 24 | 4,368 |
| Arena 普通增长 | 20,000 | 15 | 17 | 17 | 25 | 288 |
| Arena Large | 20,000 | 27 | 44 | 54 | 94 | 9,603 |
| Arena Reset | 20,000 | 19 | 20 | 27 | 33 | 191 |
| Arena Release | 20,000 | 21 | 22 | 32 | 47 | 250 |

快路径接近 10 ns 时钟底限。4,000 个样本的 P99.9 仅由约四个尾部点决定。256 KiB Chunk 的条件
增长延迟高于 64、256 和 1,024 Block 的 refill，上游 malloc/mmap 路径是可能的解释，研究未跟踪系统调用。Bump 样本含少量 Chunk 激活，
Arena 增长只测特定小 Slab。整体业务 P99 取决于各路径出现的频率。反复构建的首写用例可能复用暖页，
其 P99 变化方向与 4 MiB 批次中位数改善不同，冷页尾延迟仍有待验证。
[完整分位数](data/tail_latency.csv) · [原始样本](data/raw-evidence.zip)

## 汇编与硬件计数器

13 个定长诊断各重复五次，每个进程处理 768,000 个工作项。下表为按该数量归一化的过程总量，
计入初始化、准备、回收及循环控制。

| 探针 | cycles/工作项 | instructions/工作项 |
| --- | ---: | ---: |
| FixedBlockPool 分配与归还 | 7.10 | 23.64 |
| new/delete | 36.47 | 147.65 |
| PMR Pool | 70.29 | 332.65 |
| ObjectPool 对象对 | 16.34 | 85.64 |
| 手动对象对 | 15.94 | 82.64 |
| Arena 普通轨迹 | 13.62 | 51.67 |
| 运行期 Modulo padding | 11.99 | 22.73 |
| 运行期 Bit-mask padding | 4.64 | 16.72 |
| Large-first 混合轨迹 | 42.78 | 104.96 |
| Bump-first 混合轨迹 | 44.23 | 103.95 |
| Pre-touch OFF | 5.59 | 20.63 |
| Pre-touch ON | 6.03 | 20.85 |

CPU 2 使用 `cpu_core` PMU。原始数据包括事件运行比例、cache、branch、fault、task-clock
和 migrations。硬件事件反映允许观测的用户态范围。仅凭 fault 计数无法分离相应 cycles。
该轨迹中 Large-first 的指令略多而 cycles 略少，单个计数器的变化不足以确认机制。Release 汇编
核验了对齐指令，并提供独立的分配器探针入口。
[进程计数器 CSV](data/perf_process.csv) · [perf 原始证据](data/raw-evidence.zip) · [汇编](data/assembly/)

## 限制与验证

- 单机、单线程、单编译器。CPU 2 与 CPU 3 共享物理核心。频率、同核线程活动和后台负载未控制。
- 五次运行均值的最小至最大区间描述重复波动，和单次操作分位数、显著性区间口径不同。高 CV 及关键
  配对用例延长复测，包括 Immediate、ObjectPool、Chunk 4→5、Large-first、首次写入和部分利用率。
  全部正式运行均保留。[复测清单](data/reruns.txt)
- 暂停边界影响短操作。Fresh Pool 指分配器状态，malloc 可能复用暖页与缓存行。匿名 mmap 诊断单列。
  实验未控制实际 THP 分配。`getrusage` 是阶段差值，当前与峰值 RSS 是不同时间范围的进程数据。
- PMR 统计覆盖上游请求。描述符堆开销由容量和对象大小推断，未计入 malloc 舍入。perf 覆盖整个诊断
  进程，无法将 miss 归因到单条指令。
- 池支持单项归还，Arena 采用整批回收。正确性测试验证当前配置下的行为，未注入 SmallVector
  元数据分配失败。

历史发布中，Debug、Release 和开启泄漏检测的 ASan + UBSan 各通过 **288/288**。
Release 复现两条已有的 `SmallVector<NoDefault>` `-Warray-bounds`。Debug、带 Sanitizer
的测试和 Release Benchmark 用例构建均无编译警告，Sanitizer 检查无诊断。Release dry run
通过 Allocator **352/352** 和 Container **844/844**。核心完整性核对涵盖 **8 个头文件**和
**12 个测试文件**。数据重放生成了相同的 **19 份 CSV** 和 **23 对 PNG/SVG**。后续目录重构
再次执行了正确性、用例及数据重放检查。本次文档整合沿用这些历史执行记录。
[原发布验证](data/validation.md) · [核心完整性记录](data/core-integrity.txt) ·
[目录重构验证](../organization-validation.md)

## 设计结论

已发布版本保留固定块直接回收、ObjectPool 类型封装和 Arena 批量语义。SmallVector 明确减少初期
描述符分配。侵入式头部合并与 Pool 密度还需要更稳定的端到端对照。几何增长用更多保留容量换取更少
refill，Reset 与 Release 适用于不同复用周期。同算法对照与汇编支持运行期掩码，Large-first 的效果
取决于轨迹。这些策略实验服务于后续设计。配置 Pre-touch 时应考虑准备预算和缺页延迟要求。

## 待开展实验

Minimal Bump、全量 memset、并发分配、THP 调优与外部分配器留待后续对照。优先研究 SmallVector
4→5 边界、reserve 与首次写入之间的缺页转移，以及动态阈值与几何增长的分离。MyCppAllocator
可继续研究更稳定的 Pool 密度、更多 upstream、匹配的 PMR 适配器、跨平台对齐代码生成和更严格的
CPU 隔离。

## 复现

### 重放公开数据

命令从仓库根目录运行。归档包含清单、原始进程 JSON、诊断以及 `execution/commands.txt`。
分析在解压目录内写入 `processed/`，加 `--plots` 时还会写入 `figures/`。需要 Python 3，
绘图命令使用装有 Matplotlib 的 Python 环境。

```sh
data=docs/benchmarks/allocator/data
(cd "$data" && sha256sum -c raw-evidence.zip.sha256)
results=$(mktemp -d)
unzip -q "$data/raw-evidence.zip" -d "$results"
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
diff --strip-trailing-cr "$results/processed/summary.csv" "$data/summary.csv"
diff --strip-trailing-cr "$results/processed/tail_latency.csv" "$data/tail_latency.csv"
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

### 构建和重新运行

需要 Linux、C++20 编译器、CMake、Ninja 和 Google Benchmark 1.9+。使用
`-DMYCPPCONTAINER_FETCH_BENCHMARK=ON` 可下载固定版本 v1.9.4，也可通过
`-DMYCPPCONTAINER_BENCHMARK_ARCHIVE=/path/to/benchmark-v1.9.4.tar.gz` 使用本地归档。
分配器目标可独立于 LLVM 构建。用 `taskset -pc $$` 查看可绑定的逻辑 CPU。Intel 混合架构 Linux
可从 `/sys/bus/event_source/devices/cpu_core/cpus` 查看 P 核。原测使用 CPU 2。诊断使用
`taskset`、`perf`、`nm` 和 `objdump`。

```sh
cmake -S . -B build/allocator-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build/allocator-release --parallel
build/allocator-release/benchmarks/allocator/allocator_diagnostics --validate
build/allocator-release/benchmarks/allocator/allocator_benchmarks --benchmark_dry_run

results=build/allocator-repeat
CPU=2
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" --repeat 5 --min-time 0.02 formal
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" diagnostics
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-release \
  --output "$results" --cpu "$CPU" --repeat 5 --min-time 0.02 recheck
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

依次串行执行各阶段。复测使用 0.08 s 最短计时，复测命令的 `--min-time 0.02` 标识正式运行参数。
结果目录绑定可执行文件校验和、CPU 和正式参数。续跑沿用这些条件，配置有变化时另选输出目录。
[过滤运行示例与构建开关](../../../benchmarks/allocator/README.md)

### 打包本地交接归档

完整打包程序校验测量工作树、可执行文件、预检源码哈希、全部正式及复测样本和已准备好的交接报告。
使用相匹配的测量工作树和本地结果目录，保留同层的 `preflight/`、`logs/`、`release/` 目录。
前面的公开数据重放直接使用公开 ZIP。
[打包工具](../../../benchmarks/allocator/scripts/package_allocators.py) ·
[原始交接包与公开归档来源](data/README.md)

从当前仓库根目录将迁移后的工具复制到独立检出目录。该检出需使用测量 HEAD 并恢复实际源码快照。
选择本地实验目录的副本作为输入。

```sh
checkout=/path/to/isolated-measurement-worktree
study=/path/to/copied-local-study
handoff=MyCppContainer-Allocator-Benchmark-Results
mkdir -p "$checkout/benchmarks/allocator/scripts"
cp benchmarks/allocator/scripts/package_allocators.py benchmarks/allocator/scripts/run_allocators.py \
  "$checkout/benchmarks/allocator/scripts/"
python3 "$checkout/benchmarks/allocator/scripts/package_allocators.py" "$study/$handoff"
(cd "$study" && sha256sum -c "$handoff.zip.sha256")
```
