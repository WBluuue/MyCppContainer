# MyCppContainer Allocator Benchmark

## Executive Summary

本轮从 main 的 **5f4ddbb07d6c2cb223df1965cec04d8276e38b34** 构建。allocator-baseline
指向 **7e57e86e19e1c033151b78bf51cd926a5f2a9ccf**。两者核心头文件和正确性测试一致。
Benchmark 源码当时位于工作区。[测量输入哈希](data/measured-source.sha256)记录实际文件版本。
完成 **352 个正式 Case、1760 次独立进程测量**，每个 Case 5 次。另对 **23 个 Case**
复测 **115 次**。已保存全部 **1875 次运行记录**与独立诊断的 **292000 个单次延迟样本**。
发布回归的 Debug、Release 与 ASan/UBSan 各通过 288/288。
[发布验证](validation.md) · [复现](reproduce.md) · [完整图表](figures/README.md) · [原始证据](data/README.md)

| 模块 | Case 数 |
| --- | ---: |
| FixedBlockPool | 81 |
| ObjectPool | 24 |
| Chunk Management | 75 |
| ArenaAllocator | 100 |
| Arena 设计变体 | 20 |
| Pre-touch | 52 |

- 固定 64 B、4096 Blocks 的 LIFO 批次对照中，Growable 的 allocate/return 为
  **2.63 ns/pair**，直接 new/delete 为 **17.38**，PMR Pool 为 **14.13**。随机归还后
  Growable 增至 **4.88 ns/pair**。
- ObjectPool 与手动管理的代表性 64 B immediate 用例复测中位数为 **1.197 和 1.203 ns/pair**。
  该实验的差距接近运行波动。包装探针另有可测指令差异，不能据此概括所有调用方式的成本。
- SmallVector 的前 4 个描述符避免独立堆申请，第 5 个进入堆。4→5 的实际证据是元数据容量
  与申请次数模型；短时追加时钟读数没有给出稳定的孤立扩容优势。
- 普通混合对齐下 Arena allocate-only 为 **3.95 ns/op**，monotonic 为 **1.86**。
  标记 5% 大请求的轨迹中分别为 **14.70 和 27.95 ns/op**，后者复测为 **27.06**。
- Pre-touch 可以把缺页移到准备或 refill。Reserve 后的首次写入正式复测由 **8.60 降到
  2.62 ns/Block**，4 MiB 完整 reserve 生命周期的中位数却由 **0.652 升到 0.770 ms**。
  低利用率时准备代价与 RSS 增量更明显。

## Environment

[环境与实际编译选项](environment.md)记录了 CPU、SMT、缓存、内核、操作系统、内存、
工具版本以及起止时间。正式实验在 i9-14900HX CPU2 上串行执行，使用 Arch Linux、
GCC 16.2.1、C++20、Release -O3 -DNDEBUG、Google Benchmark 1.9.4。CPU2 属于 P-core，
共享 SMT sibling CPU3。页大小为 4096 B，THP 状态为 always，测量期间保持 powersave
Governor。CPU 频率、同核 sibling 和系统后台负载均可能影响结果。

## Methodology

[完整计时边界](methodology.md)和 [Case Manifest](data/MANIFEST.csv)定义操作单位、规模和对照组。
固定随机种子产生访问轨迹，并逐次打乱 Case 顺序。每个 formal sample 使用独立进程，
保存 Google Benchmark 原始 JSON。汇总以每次运行的 CPU ns/operation 为主，同步保存
wall time、迭代数、批大小、ops/s、均值、标准差、CV 以及运行均值的最小和最大值。
图中误差范围为五次运行均值的 min–max。该范围与单次操作延迟分布分别报告。

统计算法使用纯 Python。[汇总](data/summary.csv)每行对应一次配置、Case 与测量阶段。
[逐次数据](data/all_cases.csv)保留可追溯到原始 JSON 的每个重复。
默认 min time 为 0.02 s，复测为 0.08 s。First/refill 的定长 Case 按 256 批，
避免把极短窗口外的大量准备工作混入自适应迭代。Fresh 指分配器状态，
实际页面是否已经驻留由独立诊断验证。批次的逻辑 bytes 指请求量，不表示内存带宽。

## FixedBlockPool Analysis

**问题与控制。** 对齐 16、64 B Block、256 Blocks/Chunk。Immediate 循环归还刚取得的 Block，
Batch 维持相同大小和相同预生成回收顺序。Churn 每项释放并替换一个存活 Block，
活跃集为 4096。池型预热，普通堆按相同请求语义准备热状态。

| 对照 | Immediate ns/pair | LIFO batch ns/pair | Churn ns/replace |
| --- | ---: | ---: | ---: |
| new/delete | 6.207 | 17.384 | 6.594 |
| PMR new/delete | 10.125 | 21.649 | 10.600 |
| PMR pool | 14.746 | 14.132 | 31.453 |
| Fixed | 0.461 | 2.698 | 1.835 |
| Growable | 0.459 | 2.631 | 1.810 |

64 B Growable Immediate 的复测为 0.432 ns/pair。该值是编译器内联后的批内平均值；
归还刚得到的同一地址允许编译器折叠部分可抵消状态更新。独立 noinline perf 探针
给出另一种调用边界的证据。固定 Block 的快路径无需处理通用大小分类，其优势可见于
4096 Blocks 的批次和 Churn。Direct new 与 PMR 的相对排序随批次而变，不能把差值
全部归因于虚函数调用，还存在 libc 缓存、地址分布和可内联性的差异。

按对照耗时除以 Growable 耗时计算，该 LIFO 批次相对直接 new/delete 为 **6.61×**，
相对 PMR Pool 为 **5.37×**。这些比率对应相同的分配和回收单位。

Growable 的 LIFO、FIFO、Random 中位数分别为 **2.63、2.97、4.88 ns/pair**。
归还顺序同时改变归还访存和下一轮 Free List 布局。该对照支持局部性相关解释，
但没有单独分解 cache、TLB 和指针依赖各自的成本。

| Blocks/Chunk | Grow ns/alloc | Reserve 后 ns/alloc | 单独 Reserve µs/batch |
| ---: | ---: | ---: | ---: |
| 64 | 4.59 | 0.68 | 见逐次数据 |
| 256 | 0.98 | 0.66 | 见逐次数据 |
| 1024 | 0.99 | 0.67 | 见逐次数据 |
| 4096 | 0.57 | 0.58 | 见逐次数据 |

Grow 与 Reserve 使用同一个 Growable Policy。该表的分配段排除批量归还与 Reserve 准备，
结论是 Reserve 减少运行期工作。64 Blocks/Chunk 的 Grow 距离较大；
4096 Blocks 恰为一个 Chunk，差距未显著超出短测波动。条件 refill 的 tail 另见下文，
其中 4096 Blocks 比 64/256/1024 Blocks 慢。较大的请求可能落到不同的 libc 路径，
本实验没有定位内部路径。Bulk Release 用例提供每批耗时，逐块通用释放和整池 Chunk
释放采用不同实现语义，比较时保持批次单位。
[全部 FixedBlockPool 数据](data/fixed_block_pool.csv) ·
[归还顺序](figures/fixed-order.svg) · [Reserve 与 Chunk sweep](figures/fixed-reserve.svg)

## ObjectPool Analysis

**问题与对照。** 相同的 T、对齐、值初始化、观测写入和析构语义。非平凡类型的动作局限
在对象自身，避免额外 Heap Allocation 掩盖分配器。按固定种子比较 immediate、batch、
随机销毁与 churn，并使用 64 B 过度对齐和 16/64/256 B 普通形状。

64 B Immediate 的原测中位数：new/delete **6.97**、PMR Pool **14.91**、手动
**1.204**、ObjectPool **1.171 ns/pair**。手动和 ObjectPool 得到 **1.203 与 1.197**
的复测中位数。非平凡 Churn 下两者原测约 **3.39 与 3.22 ns/replace**。
独立 noinline 探针的过程级摊销指令为手动 **82.64**、ObjectPool **85.64 instructions/pair**，
具体内联与生成代码可查汇编。正式用例没有显示稳定、具决定性的封装时间开销。
此结论限于这些对象、编译选项和热态路径。异常时的构造回滚由正确性测试验证，
其代价不属于这组正常路径数据。
[完整数据](data/object_pool.csv) · [对象图](figures/object.svg) ·
[ObjectPool 汇编](data/assembly/probe_object_create.txt) · [手动汇编](data/assembly/probe_manual_create.txt)

## Chunk Management Analysis

**控制变量。** 三种参考 Pool 使用同一 64 B Block、16 B Alignment、固定 Blocks/Chunk、
Bump Pointer 和 LIFO Free List。Intrusive 将 Header 与 payload 合入一次 PMR 申请；
vector 与 SmallVector 管理真正的 PoolChunk。Metadata-only 则使用等大小和对齐的代理。
其中 Intrusive 的合成节点新建/销毁包含节点堆成本，纯遍历阶段只读已创建描述符。

| 参考布局 | Pool 对象 B | 4 Chunk 元数据堆 B | 5 Chunk 元数据堆 B | 4→5 估算独立分配次数 | 每 Chunk 合并额外 B |
| --- | ---: | ---: | ---: | --- | ---: |
| vector | 64 | 160 | 320 | 3→4 | 0 |
| SmallVector<…,4> | 224 | 0 | 320 | 0→1 | 0 |
| intrusive | 48 | 0 | 0 | 0→0 | 32 |

独立申请次数从描述符 capacity 的变更推导，不计入 PMR 申请次数。Intrusive 的 32 B
为 Header 与 Padding；例如 1024 B payload 时上游请求 1056 B。Pool 本体大小是参考版本
的 sizeof，SmallVector 额外 160 B 与四个描述符内联槽一致。

| 参考布局 | 64 Chunks fresh ns/alloc | 64 Chunks warm ns/pair | 1024 描述符纯遍历 ns/项 |
| --- | ---: | ---: | ---: |
| vector | 4.297 | 3.635 | 0.201 |
| SmallVector | 4.116 | 4.785 | 0.192 |
| intrusive | 5.143 | 3.718 | 0.958 |

SmallVector 第 4/5 次代理追加为约 275/279 ns，暂停边界本身开销相近，不能从几 ns
推出真实扩容成本。独立的 metadata 相位在每批 32 个结构上测量纯描述符构建和销毁，
作为另一证据。1024 描述符下，连续容器的纯遍历耗时约为链表的五分之一。正常分配和回收
快路径不访问 Chunk Metadata，端到端结果没有显示同等幅度的优势。64 个独立 Pool 的 density
中 vector/Intrusive 原测 CV 约 27%/80%，复测约 51%/61%，继续保留不稳定结论。
[分配模型](data/chunk_layout.csv) · [纯元数据生命周期](data/metadata_phases.csv) ·
[端到端明细](data/chunk_management.csv) · [4→5 边界](figures/chunk-boundary.svg)

## ArenaAllocator Analysis

**计时与控制。** 请求轨迹和输出数组相同。Allocate-only 将释放放在计时外，并在每轮
归还存储。Lifetime 包括构造、分配、每笔首次写入和回收。monotonic 默认动态
与调用者给定 Buffer 单列；给定 Buffer 的准备成本计入 lifetime。表中是 CPU ns/alloc。

| 轨迹 | 批次 | Arena | monotonic | new | PMR new |
| --- | ---: | ---: | ---: | ---: | ---: |
| 固定 64 B | 4096 | 2.50 | 1.94 | 27.18 | 18.93 |
| Mixed-size + Mixed-alignment | 4096 | 3.95 | 1.86 | 76.72 | 39.51 |
| 标记 1% 64 KiB | 256 | 10.42 | 12.78 | 37.93 | 17.76 |
| 标记 5% 64 KiB | 256 | 14.70 | 27.95 | 75.38 | 42.46 |
| 标记 1% 1 MiB | 256 | 20.59 | 15.20 | 43.56 | 32.24 |

5% 行来自 256 次申请、初始 Slab 为 4096 B 的确定性轨迹。每 20 项标记一次，从第
0 项开始，因此有 13 项请求 64 KiB，其余项请求 64 B。回收在计时外。
普通混合轨迹的标准库有利，部分 64 KiB 混合轨迹
的 Arena 有利。1 MiB 轨迹顺序反转，
可能涉及资源增长和上游分配行为。不同轨迹组合下不承诺统一快慢。5% 64 KiB monotonic
复测中位数 27.06 ns/alloc，CV 从约 28% 降至 3.5%。

**Reset vs Release。** 16、64、256、4096 个 64 B 请求分别覆盖小于首块、恰好首块及
多 Slab 工作集。16 请求的周期中位数为 Reset **2.15**、Release **3.47 ns/alloc**；
4096 请求为 **5.11 与 7.21**。独立回收图采用 ns/batch。Large 混合也通过相同方式
测量。Reset 的收益与保留首块容量对应；如果调用者要求全量归还，应按 Release 语义比较。

**Alignment 和判断顺序。** 运行期混合对齐的 Modulo/Bit-mask 为 **3.83/2.11 ns/alloc**，
编译期恒定 Alignment arm 为 **1.70/1.65**。运行时 Modulo 探针含 div，掩码探针使用 and，
常量 64 两者都生成 and。变体共享所有权、参数检查和容量算法。
Large-first 与 Bump-first 在固定请求为 **2.63/2.59**、1% 大型轨迹 **13.40/12.74**、
5% 大型轨迹 **24.33/24.92**。最后一组复测为 **24.62/25.24**；
这组差异小，且方向随轨迹变化。运行校验处理了相同分配语义。

另一个独立的动态阈值诊断使用同样的 4096 B 初始大小和 512 次申请。
1% 标记轨迹中实际 Large 为 **5 次**，5% 标记轨迹中为 **24 次**。
实际分类取决于当时的阈值，512 次诊断的分类次数仅适用于该诊断轨迹。
**Growth Policy** 在所有请求均小于初始 Slab 的固定轨迹上对比，隔离分类效应；
4096 初始、512 个请求的倍增/固定为约 **2.73/2.86 ns/alloc**，该差距接近波动。
更明显的差异是上游调用和持有容量。
[正式数据](data/arena_allocator.csv) · [设计对照](data/arena_variants.csv) ·
[Reset/Release 图](figures/arena-reclaim.svg) · [实际 Large 计数](data/arena_memory.csv)

## FixedBlockPool Pre-touch Analysis

四个主对照统一采用 Growable Policy，仅切换 reserve 和逐页写入。
正式结果全部使用相同 new_delete_resource，mmap 单列用于新映射诊断。
设定 4 MiB 总容量、64 B Block、1024 Blocks/Chunk，并分别测量不访问、首次写一个字节、
首次完整写、Setup、增长、暖态、Churn、顺序/随机访问和 Release。

| 准备策略 | Allocation-only ns/Block | Allocation + First Write ns/Block | Warm ns/pair | 全生命周期 ms/batch |
| --- | ---: | ---: | ---: | ---: |
| Grow OFF | 1.32 | 8.52 | 0.735 | 0.599 |
| Grow ON | 7.77 | 9.28 | 0.765 | 0.650 |
| Reserve OFF | 0.67 | 8.77 | 0.729 | 0.652 |
| Reserve ON | 0.63 | 2.50 | 0.736 | 0.770 |

Reserve + Pre-touch 的组合把写入代价移出运行阶段。Reserve setup 独立测量
OFF **0.038 ms**、ON **0.508 ms**；在运行期间增长时逐页写入会延长 refill。
复测首次写入 OFF **8.60**、ON **2.62 ns/Block**，下降约 **69.6%**，暖态结果接近。
完整 4 MiB 生命周期在正式测量中由 **0.652** 增至 **0.770 ms**，增加约 **18.2%**。
Pre-touch 允许将缺页成本移到较早阶段，页面仍受操作系统的正常回收策略管理。

**缺页计数与阶段定位。** 同一 mmap 后端、五个独立进程、4 MiB 工作集。下表是
Minor Fault 中位数。进程启动本身也会贡献缺页；阶段边界在 getrusage 外计时。
检查每页写入量和目标请求范围，ON 在该场景写 1024 个字节，分布于 1024 个页。

| 策略 | Reserve | Allocate | First write |
| --- | ---: | ---: | ---: |
| Grow OFF | 2 | 1 | 1024 |
| Grow ON | 2 | 1025 | 0 |
| Reserve OFF | 2 | 0 | 1024 |
| Reserve ON | 1026 | 0 | 0 |

以上说明了缺页从首次写入转移到 reserve 或 allocate，预分配本身也可以留下未访问页。
实际 malloc 可能给出已触页空间，不能用 Fresh Pool 推断 Fresh Pages。
new_delete 和 mmap 的进程阶段数据分开保留，Major Fault 也在原始记录中。

**低利用率。** 对预留 64 MiB 且只使用约 10% 的 new_delete 场景，First Write
后进程 RSS 中位数 OFF/ON 约 **12.1/69.8 MiB**。两组 held storage 都是 64 MiB，
实际 live payload 约 6.4 MiB。正式生命周期 OFF/ON 约 **1.17/13.96 ms**，
100% 利用率时约 **15.15/17.90 ms**。提前触碰的页数不等于 RSS 增量，峰值还包含
进程创建和历史阶段。跨场景优化需明确是否有初始化预算和 tail SLA。
[Pre-touch 正式数据](data/pretouch.csv) · [各阶段原始进程](data/raw-evidence.zip) ·
[Page Fault 图](figures/pretouch-faults.svg) · [RSS 图](figures/pretouch-rss.svg)

## Memory Utilization

CountingMemoryResource 在独立诊断中记录分配、释放、累计、当前和峰值请求字节。
利用率取同一时点的 live payload / held upstream bytes。metadata heap 与 RSS
有各自的数据来源和模型，不计入 PMR capacity。FixedBlockPool 的 Block stride、
未用 Blocks、IN/OUT 调用和再次使用 Free List 时的复用数量可由
[FixedBlockPool 快照](data/pool_memory.csv)核对。

Arena 4096 B 初始、512 次 mixed-align 请求中，held **126976 B**，live **102500 B**，
Padding **16253 B**，旧 Slab 尾部 **703 B**，当前尾部 **7520 B**。
reset 后保留 **4096 B**，release 后 upstream held 归零。

| 初始 Slab | 对照 | 8192 个普通请求的 upstream 调用 | Held B | 未用 B |
| ---: | --- | ---: | ---: | ---: |
| 1024 | 二倍 | 10 | 1047552 | 523264 |
| 1024 | 固定 | 512 | 524288 | 0 |
| 4096 | 二倍 | 8 | 1044480 | 520192 |
| 4096 | 固定 | 128 | 524288 | 0 |
| 16384 | 二倍 | 6 | 1032192 | 507904 |
| 16384 | 固定 | 32 | 524288 | 0 |

4 KiB 初始大小和 512 KiB live payload 下，二倍策略持有 **1020 KiB**，利用率
约 **50.2%**，固定策略持有 **512 KiB**。固定大小在所选工作集刚好整除 Slab，
二倍策略刚跨越一个增长边界。利用率随工作集与增长边界的相对位置变化。
[汇总](data/memory_utilization.csv) · [Arena 分解](data/arena_memory.csv) ·
[增长诊断](data/growth_memory.csv)

## Tail Latency

steady_clock 围住一次操作。计时器基线未扣除。Growth 采样在已用尽的 Chunk/Slab 后
触发，避免极少条件样本混入总体。First-write 样本在窗口内包括 allocate + byte write。
Arena reset/release 样本均先构造同样的普通及 Large Slab 布局。Raw 采样值单位为 ns。

| 路径 | 样本 | P50 | P95 | P99 | P99.9 | Max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 计时器 | 20000 | 10 | 10 | 11 | 11 | 31 |
| FixedBlockPool Free List | 20000 | 10 | 12 | 12 | 13 | 187 |
| FixedBlockPool Bump | 20000 | 10 | 13 | 14 | 32 | 5784 |
| Chunk growth，64 Blocks，OFF | 20000 | 20 | 21 | 24 | 34 | 557 |
| Chunk growth，64 Blocks，ON | 20000 | 23 | 27 | 28 | 34 | 568 |
| Chunk growth，4096 Blocks，OFF | 4000 | 675 | 935 | 2994 | 4357 | 24223 |
| Reserve 首次写 OFF | 20000 | 12 | 13 | 13 | 14 | 4003 |
| Reserve 首次写 ON | 20000 | 11 | 14 | 16 | 37 | 6411 |
| Arena 快路径 | 20000 | 11 | 12 | 12 | 24 | 4368 |
| Arena 普通增长 | 20000 | 15 | 17 | 17 | 25 | 288 |
| Arena Large | 20000 | 27 | 44 | 54 | 94 | 9603 |
| Arena Reset | 20000 | 19 | 20 | 27 | 33 | 191 |
| Arena Release | 20000 | 21 | 22 | 32 | 47 | 250 |

靠近 10 ns 的路径受时钟底限影响。短样本的 4000 次 P99.9 只有约四个尾部点，仅供观察。
4096 Blocks 的 256 KiB Chunk 在本次配置中有较高的条件扩容延迟。可能涉及上游分配路径，
该实验没有系统调用跟踪。Bump Pointer 轨迹含少量 Chunk 激活，Arena Growth 轨迹
只覆盖特定的小型 Slab。表中各路径的分位数描述构造状态下的操作，无法代替整体业务请求分布。
这里重复构造的小型 Reserve 首写可能复用同一热页，不能用其 P99 推断 4 MiB 冷批次已改善；
观察到的 P99 方向甚至相反。缺页迁移应结合 mmap 整阶段结果。
[完整分位数](data/tail_latency.csv) · [全部原始样本](data/raw-evidence.zip) ·
[延迟图](figures/tail-latency.svg)

## perf & Assembly

13 个固定迭代诊断各运行 5 次，核心事件、分支、cache 及软件事件均有原始输出。
每个进程有 768000 个工作项。下列每项计数是**进程总量摊销**，
计数范围包括进程启动、准备、释放和循环控制。它与 Google Benchmark 暂停区间不同。

| 探针 | cycles/工作项 | instructions/工作项 |
| --- | ---: | ---: |
| FixedBlockPool allocate/return | 7.10 | 23.64 |
| new/delete | 36.47 | 147.65 |
| PMR Pool | 70.29 | 332.65 |
| ObjectPool 对象对 | 16.34 | 85.64 |
| 手动对象对 | 15.94 | 82.64 |
| Arena 普通轨迹 | 13.62 | 51.67 |
| Modulo 运行期 Padding | 11.99 | 22.73 |
| Bit-mask 运行期 Padding | 4.64 | 16.72 |
| Large-first 混合轨迹 | 42.78 | 104.96 |
| Bump-first 混合轨迹 | 44.23 | 103.95 |
| Pre-touch OFF | 5.59 | 20.63 |
| Pre-touch ON | 6.03 | 20.85 |

在 CPU2 使用 cpu_core 事件。原始记录提供运行比例、miss、branches、fault、
task-clock 和 migrations。硬件事件仅覆盖允许的用户态范围，不能把 faults 直接从 cycles
中拆除。分支顺序没有显示单一确定机制，例如 Large-first 的进程指令略多而 cycles 略少。
需结合多次运行、指令形状和分类一致性判断，不能把单个 miss 变化当作因果。

[运行期 Modulo](data/assembly/probe_mod_runtime.txt) 生成 div，
[运行期 Bit-mask](data/assembly/probe_mask_runtime.txt) 使用 and。
[常量 Modulo](data/assembly/probe_mod_constant.txt) 和
[常量 Bit-mask](data/assembly/probe_mask_constant.txt) 均有 and 掩码。
[FixedBlockPool](data/assembly/probe_fixed_alloc.txt)、[Free List 归还](data/assembly/probe_fixed_free.txt)、
[ObjectPool](data/assembly/probe_object_create.txt)、[Arena](data/assembly/probe_arena_alloc.txt) 和两种
[判断顺序](data/assembly/)均可查实际 Release 汇编。
[全部 perf 原始输出](data/raw-evidence.zip) · [机器可读事件](data/perf_process.csv)

## Unexpected Results and Reruns

- **Pre-touch 运行时收益未转化为整轮加速。** 首写减少的成本在 reserve 或 refill 重新出现。
  相同后端的 mmap 故障阶段对照支持这个解释。低利用率的同轮 RSS 增量也有独立观察。
- **0.46 ns/pair 不等于一次调用的延迟。** 0.432 ns/pair 复测保持同一量级；
  使用 noinline 的固定次数诊断和时钟 tail 后，归一化单位与直接调用成本的差别清楚。
- **SmallVector 的堆边界与速度边界不同。** 描述符从 4 到 5 时确有可识别的堆申请。
  单元计时相近不构成内联策略失效的证据，整批元数据、Pool 尺寸和稳态数据更适合一起判断。
- **monotonic 的 5% 大型混合有一次明显慢运行。** 原始 CV 约 27.7%，复测约 3.5%。
  复测中位数接近原测。两组结果均保留。
- **密度数据仍有未解波动。** 64 Pool 的 Intrusive 原测/复测 CV 约 80%/61%，vector 约
  27%/51%。目前不能分离频率、SMT 干扰及 Pool 布局。当绝对差值很小，保留不确定结论。

复测策略取高 CV 案例并加入成对决策对照：Immediate、ObjectPool、Chunk 4→5、
Large-first、First Write 及 Pre-touch 部分利用。没有以偏离预期为由删除任何正式样本。
[复测清单](data/reruns.txt) · [全部重复](data/all_cases.csv)

## Limitations

[限制清单](limitations.md)覆盖单机、计时边界、资源统计、尾部样本和 perf 范围。
未安排可选 Minimal Bump 或 memset 变体。正式 352 个 Case 和 23 个复测 Case 均完成，
实验框架之前的构建及烟测问题留有日志。

## Design Conclusions

保留固定 Block 的直接回收、ObjectPool 的类型封装和 Arena 的批量语义。
SmallVector 对少量 Chunk 的分配收益有明确证据；大规模 Pool density 和 Intrusive
合并 Header 的取舍需要更稳定的端到端复测。几何增长能减少 refill，但要与保留空间一起评估。
Reset 和 Release 有不同保留语义，适用于不同生命周期。运行期 Bit-mask 有汇编与同算法对照
支持，Large-first 的整体收益取决于轨迹。两项都不作为当前实现变更。
Pre-touch 更适合作为按 workload 选择的准备策略，而非默认打开的总体性能优化。

## Future Work

优先复现三个有判别力的实验：SmallVector 4→5 边界、Reserve 与第一次写入的 Fault 迁移、
以及动态阈值与几何增长分离。MyCppAllocator 可继续研究稳定的 Pool density、更多上游、
公平的 PMR 适配器实验、跨平台对齐代码生成和更严格的 CPU 隔离。
