# Allocator Benchmark 方法

[English](methodology.md) | [简体中文](methodology.zh-CN.md)

本套件测量 `allocator-baseline` 对应的分配器实现。可独立于使用 LLVM 的容器
Benchmark 进行构建。以下命令从仓库根目录执行。

```sh
cmake -S . -B build/allocator-study/release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DMYCPPCONTAINER_ENABLE_ALLOCATOR_BENCHMARKS=ON \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

cmake --build build/allocator-study/release --parallel 3
build/allocator-study/release/benchmarks/allocator/allocator_diagnostics --validate
build/allocator-study/release/benchmarks/allocator/allocator_benchmarks --benchmark_dry_run
```

使用已安装的 Google Benchmark 1.9+，也可通过
`MYCPPCONTAINER_FETCH_BENCHMARK` 和 `MYCPPCONTAINER_BENCHMARK_ARCHIVE` 使用
固定版本 1.9.4 的归档。Allocator 目标无需链接 LLVM。带 Sanitizer 的用例验证使用
独立 Debug 构建，并启用 `MYCPPCONTAINER_BENCHMARK_SANITIZERS`。CTest 则由
`MYCPPCONTAINER_ENABLE_SANITIZERS` 独立控制。

从内核的 `cpu_core` CPU 列表选择机器允许绑定的 P 核。记录中的主机使用 CPU 2。
按顺序执行以下命令，最后一步的 Python 环境需要 Matplotlib。已有实验输出应放在
独立目录保存。

```sh
results=build/allocator-study/MyCppContainer-Allocator-Benchmark-Results
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 --repeat 5 --min-time 0.02 formal
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 diagnostics
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results"
python3 benchmarks/allocator/scripts/run_allocators.py --build build/allocator-study/release \
  --output "$results" --cpu 2 --repeat 5 --min-time 0.02 recheck
python3 benchmarks/allocator/scripts/analyze_allocators.py "$results" --plots
```

## 计时边界

Runner 将用例与子进程命令记入输出目录。每个正式样本来自一个 Google Benchmark
进程，报告该次运行的平均值。五次重复分别以固定随机序列打乱用例顺序，成功 JSON
逐个写入检查点。结果目录关联正式参数和可执行文件哈希，续跑需沿用这些条件。
独立的 C++ 诊断程序输出 CSV 或操作次数。

| 分组 | 计时范围 |
| --- | --- |
| F | Immediate 和 Batch 测量从已准备好的池分配和逐 Block 归还的耗时。Churn 在固定数量的活跃 Block 中归还并替换一个。Warm Allocation 排除归还。Fresh Allocation 从新构造的分配器开始，Fixed 组在计时外预留足量 Block。Reserve 和 Grow 对照使用同一 Growable 策略。Bulk Release 单独测一整批回收。 |
| O | 每次操作构造并销毁相同类型的对象，或替换一个活对象。各组都写入并观测对象。非平凡对象有局部构造函数及可观测的析构函数，内部无堆分配。 |
| C | 纯元数据追加在计时外准备前 `n-1` 个描述符，只计第 n 次追加。Vector 变体存放与 PoolChunk 大小和对齐相同的可移动代理。Intrusive 元数据每个描述符计入一次堆节点申请。遍历对已初始化的描述符值求和。端到端变体都使用 64 B Block、16 B 对齐、侵入式 Block Free List（空闲链表）和相同的 Bump Pointer 逻辑。Intrusive 所有权将头部和 Block 存储合入一次上游请求。密度用例按打乱顺序访问多个已经预热的池对象。 |
| A | Allocation-only 提前构建指针表，回收位于计时外。调用者提供的 monotonic 缓冲区在 Allocation-only 的计时外分配和初始化，在 Full Lifetime 的计时内准备。Full Lifetime 计入构造、分配、每个请求的一字节写入及回收。重复循环和单独回收分别测量。 |
| D | Allocation-only 在同一个实验实现中每次只切换一项策略参数。增长用例中，每笔请求均可由初始 Slab 容量容纳，因此固定增长和倍增组均接收普通请求。运行期对齐取自输入向量，常量对齐在分配调用处使用字面量，算术的编译结果由独立汇编探针核验。 |
| P | 四个主要对照均使用 Growable FixedBlockPool，只切换提前 reserve 和是否转发 Pre-touch（预触碰）。单独设定 reserve、首次分配、一字节或整个 Block 的首次写入、refill、暖态复用、顺序或随机访问、Churn 与 Release 的计时边界。完整生命周期计入所选 reserve、分配、每 Block 写一字节和 Release。空池句柄和指针表的构造位于 P 组计时外。 |

Arena 的两个 PMR 对照都使用 libstdc++ 的 monotonic resource，一个用初始大小构造，
另一个用调用者持有的初始缓冲区。新建分配器也可能从堆取得已使用过的页。`mmap`
阶段诊断在两组使用新的匿名映射，数据单独保存。使用 volatile 的 Pre-touch 循环
在分配区间覆盖的每一页写一字节，包括开头和末尾只部分相交的页。

## 计数与统计

`ops_per_batch` 定义归一化分母。例如逐 Block 归还的批量对照按每 Block 一次操作，
独立 Release 则按整批一次操作。处理结果同时保留原始批耗时和归一化后的 CPU 及
挂钟时间。RSS 曲线下面积、存活 payload、持有的 upstream 字节和累计字节各有
不同含义。

CountingMemoryResource 独立于 Google Benchmark 计时。通过 `std::allocator`
分配的元数据由 PMR 计数范围之外的分配器管理。布局诊断通过描述符容量与大小估计
堆元数据字节数。Arena 内存快照从请求流重建普通 Slab 和 Large Slab 路径，并用
上游轨迹核验每次 refill。

尾延迟用 `steady_clock` 围住单次操作，保留计时器开销，并与重复测量的均值分开
报告。增长和 Pre-touch 延迟在预置条件满足时采样。纯计时器样本用于对照开销。
perf 使用固定循环次数，计数范围为整个进程，包括准备和清理。反汇编对应 Release
可执行文件中的实际 noinline 探针，正式分配器实现保持原样。

[正式用例及数据](data/README.md) · [图表](figures/README.md) · [完整报告及结论限制](report.md)
