# MyCppContainer 基线性能报告

## 执行摘要

源码基线为 `97f239db7d91329cbe602bdc31d03d6656dd28b4`。Tag 和工作区信息见 `git_baseline.txt`、`environment.txt`。
采集 **844 个用例 × 5 次**正式样本，另有 56 个用例独立进程复测。
计时按实验分布为 B 292 组，C 58 组，D 134 组，E 176 组，F 128 组，I 56 组。布局、对象操作及容量轨迹由独立运行产生。

- 追加 4 个 int 的完整生命周期，Vector / 自制 SmallVector，中位数为 **26 / 4.96 ns/op**，比值 5.24。
- 自制 SmallVector 完整生命周期，追加 9 个 / 8 个 int，中位数为 **14.3 / 7.04 ns/op**，比值 2.03。 复测中位数为 14.3 和 6.95。
- Vector 追加 64 个 int，完整生命周期含自然增长 / 含一次 reserve，中位数为 **70.6 / 30.7 ns/op**，比值 2.30。
- 32 个 64 字节元素装满后的 Heap → Heap 单次追加，自制 / LLVM，中位数为 **65.3 / 65.5 ns/op**，比值 1.00。
- 已有足够容量的 64 元素拷贝赋值，自制 / LLVM，中位数为 **30.8 / 22.5 ns/op**，比值 1.37。
- 双方均为非空 Inline 的移动赋值，自制 / LLVM，中位数为 **22.9 / 20.5 ns/op**，比值 1.12。 复测中位数为 23.6 和 20.5。
- 自制 SmallVector 顺序下标 / 裸指针扫描，中位数为 **0.0985 / 0.0984 ns/element**，比值 1.00。 复测中位数为 0.0947 和 0.0953。
- 扫描 4096 个各含 4 个 u64 的容器，Vector / 自制 SmallVector，中位数为 **1.17 / 1.26 ns/object**，比值 0.93。 复测中位数为 1.14 和 1.24。

## 环境和正确性

```text
Intel(R) Core(TM) i9-14900HX
Linux 6.18.64-1-lts x86_64 GNU/Linux
Google Benchmark 1.9.4
LLVM 23.1.5
libstdc++ 16 (20260810)
Affinity command: taskset -c 6
Logical siblings: 6-7
Governor: powersave
L1d cache:                               896 KiB (24 instances)
L2 cache:                                32 MiB (12 instances)
L3 cache:                                36 MiB (1 instance)
c++ (GCC) 16.2.1 20260810
cmake version 4.5.1
debug: 206/206 passed, 0 compiler warnings
release: 206/206 passed, 2 compiler warnings
sanitized: 206/206 passed, 0 compiler warnings
```

附加警告检查记录如下。

```text
/usr/include/c++/16/bits/stl_construct.h:110:16: warning: array subscript 0 is outside array bounds of ‘{anonymous}::NoDefault [0]’ [-Warray-bounds=]
tests/test_small_vector.cpp:22:37: warning: array subscript 0 is outside array bounds of ‘{anonymous}::NoDefault [0]’ [-Warray-bounds=]
```

完整编译参数、CPU/Cache/NUMA、内存、绑定、依赖版本及动态链接记录见 `environment.txt`。
带泄漏检测的 ASan/UBSan 基准验证了 844 个夹具，50 个 smoke 用例成功，无 Sanitizer 诊断。

## 四种容器的设计差异

- libstdc++ 的 `std::vector` 在本环境使用堆存储，容量足够时可复用目标的分配。
- `Vector` 固定使用 `std::allocator<T>`，持有堆块并逐元素管理生命周期。拷贝赋值先构造独立副本再提交。
- `SmallVector` 具有内联存储和堆存储。堆移动摘取所有权，双方有活 Inline 元素时先暂存再提交。这些路径要保护可能被旧目标元素间接持有的源。
- LLVM `SmallVector` 的元数据宽度随类型选择，平凡类型可用外部 `grow_pod`。目标分配复用、元素赋值和容量增长策略需要独立考虑。

## 方法和计时范围

Release 无 Sanitizer，统一 C++20 编译。LLVM 链接系统预编译库，库本身的编译参数可能不同。
端到端追加含构造、追加和析构。隔离的增长、复制和移动每轮重建 16 个有效夹具。赋值内清理旧目标计时，夹具准备和最终销毁暂停计时。
CPU 时间中位数为主要指标，保留每次重复的 CPU 和墙钟时间、均值、样本标准差和 CV。
加速比为 `baseline_time / candidate_time`，组内基线显式记录。固定对象预算采用 ns/object，跨存储模式的单次扩容分组。
完整范围见 `methodology.md`。

## 核心结果

| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |
|---|---|---:|---:|---:|---:|
| 空构造+析构 | int · 0 | 3.03 | 2.65 | 2.97 | 2.85 |
| 自然追加 | int · 4 | 27.56 | 25.98 | 4.96 | 3.95 |
| 自然追加 | int · 8 | 36.26 | 35.07 | 7.04 | 10.04 * |
| 自然追加 | int · 9 | 43.33 | 41.91 | 14.25 | 15.11 |
| 自然追加 | int · 64 | 71.27 | 70.58 | 50.07 | 146.29 |
| 先 reserve 后追加 | int · 64 | 31.07 | 30.73 | 40.88 | 40.22 |
| 自然追加 | int · 1024 | 508.19 | 518.27 | 564.37 | 608.71 |
| 单次满容量追加¹ | int · 8 | 24.77 | 25.35 | 25.48 | 23.91 |
| 堆满后单次追加 | int · 32 | 25.50 | 27.27 | 26.30 | 37.16 |
| 堆满后单次追加 | blob64 · 32 | 57.09 | 62.18 | 65.29 | 65.48 |
| 拷贝构造 | int · 4 | 26.69 | 25.02 | 18.01 | 18.93 |
| 容量足够的拷贝赋值 | int · 64 | 21.82 | 28.62 | 30.84 | 22.54 |
| 短字符串追加 | string8 · 9 | 62.16 | 97.25 | 37.39 | 38.82 |
| 长字符串追加 | string128 · 9 | 104.00 | 139.70 | 86.38 | 80.10 |
| 非空目标移动赋值¹ | int · 4 | 22.89 | 24.49 | 22.95 | 20.49 |
| 堆源到堆目标移动赋值 | int · 64 | — | — | 20.82 | 20.82 |

单位 ns/op。¹ 同元素量对照可能跨存储模式。* CV > 10%。† 低于 1 ns/op，接近计时底噪。

## 存储、对象操作和分配

| 容器 | sizeof / alignof（int） | 初始容量 | int 自然增长路径 |
|---|---:|---:|---|
| std::vector | 24 / 8 B | 0 | 0 → 1 → 2 → 4 → 8 → 16 → … → 4096 |
| Vector | 24 / 8 B | 0 | 0 → 1 → 2 → 4 → 8 → 16 → … → 4096 |
| SmallVector | 56 / 8 B | 8 | 8 → 16 → 32 → 64 → 128 → 256 → … → 4096 |
| LLVM SmallVector | 48 / 8 B | 8 | 8 → 17 → 35 → 71 → 143 → 287 → … → 4607 |

整数对象的其他字节包含元数据与填充。当前字符串布局为 8 字符（data 位于对象内）、128 字符（data 位于对象外）。
对象操作计数以被测操作完成为界，排除了夹具最终析构。探针的可抛移动签名与非抛签名分别采集。

| 操作 / 条件 | 容器 | 构造 | 拷贝构造 | 移动构造 | 拷贝赋值 | 移动赋值 | 析构 | 结果模式/容量 |
|---|---|---:|---:|---:|---:|---:|---:|---|
| append_one / full_inline / 8 | small | 1 | 0 | 8 | 0 | 0 | 8 | heap/16 |
| copy_assign / sufficient / 4 | small | 0 | 4 | 4 | 0 | 0 | 6 | inline/8 |
| move_assign / nonempty_target / 4 | small | 0 | 0 | 8 | 0 | 0 | 10 | inline/8 |
| move_assign / heap_target / 4 | small | 0 | 0 | 4 | 0 | 0 | 6 | inline/8 |
| copy_assign / sufficient / 64 | small | 0 | 64 | 0 | 0 | 0 | 2 | heap/64 |
| move_assign / nonempty_target / 64 | small | 0 | 0 | 0 | 0 | 0 | 2 | heap/64 |
| append_one / full_inline / 8 | llvm | 1 | 0 | 8 | 0 | 0 | 8 | heap/17 |
| copy_assign / sufficient / 4 | llvm | 0 | 2 | 0 | 2 | 0 | 0 | inline/8 |
| move_assign / nonempty_target / 4 | llvm | 0 | 0 | 2 | 0 | 2 | 4 | inline/8 |
| move_assign / heap_target / 4 | llvm | 0 | 0 | 2 | 0 | 2 | 4 | heap/32 |
| copy_assign / sufficient / 64 | llvm | 0 | 62 | 0 | 2 | 0 | 0 | heap/64 |
| move_assign / nonempty_target / 64 | llvm | 0 | 0 | 0 | 0 | 0 | 2 | heap/64 |

堆接管、增长和地址变化为独立观测。分配列采用容量或所有权轨迹推导的存储增长/接管事件。
`malloc`、`realloc`、`free` 和 `new/delete` 的实际调用次数未采集。
本轮保留了 `SmallVector` 的异常安全和间接所有权语义。

## 访问和密度

| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |
|---|---|---:|---:|---:|---:|
| 顺序下标 | u64 · 4096 | 0.100 | 0.099 | 0.099 | 0.099 |
| range-for | u64 · 4096 | 0.099 | 0.099 | 0.099 | 0.099 |
| 裸指针 | u64 · 4096 | 0.098 | 0.098 | 0.098 | 0.099 |
| 随机索引 | u64 · 4096 | 0.201 | 0.202 | 0.197 | 0.199 |
| 大规模随机索引 | u64 · 262144 | 0.539 | 0.541 | 0.543 | 0.526 |

单位 ns/element。

| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |
|---|---|---:|---:|---:|---:|
| 4096 个空容器 | u64 · 0 | 0.38 | 0.21 | 0.26 | 0.25 |
| 4096 个小容器 | u64 · 4 | 1.40 | 1.17 | 1.26 | 1.15 |
| 4096 个混合容器 | u64 · 0 | 1.55 | 1.41 | 1.68 | 1.65 |
| 约 1 MiB 对象数组 | u64 · 4 | 1.35 | 1.23 | 1.22 | 1.15 |

单位 ns/object。1 MiB 为对象数组预算，容器外部堆存储单独存在。

## perf 和汇编

`perf stat` 运行了 18 个用例/事件组，18 个命令成功。
每组重复三次。以下为进程级用户态计数，含初始化、校准和暂停计时阶段。事件可用性和复用比例见 `perf_results.txt`。

| 单独进程的用例 | cycles | instructions |
|---|---:|---:|
| small_append | 987732083 | 6281534049 |
| first_overflow | 1181261764 | 3797351084 |
| heap_growth | 1484665273 | 5756825366 |
| copy_assign | 943434328 | 2717965722 |
| inline_move_assign | 967828136 | 2776012992 |
| small_objects_scan | 1013479933 | 6720504991 |

进程迭代数会随校准变化，因此不从这些总量计算单次操作的计数。

`assembly_notes.md` 保存同一 Release 配置下的局部汇编。独立求和与追加入口用于检查代码形状。
实际延迟仍受用例代码生成、容量轨迹和分配器影响。

## 波动和局限

正式采样有 **54 / 844** 组 CV > 10%。另有 4 组低于 1 ns/op，这些极短操作受测量底噪和编译器代码生成影响，汇总不计算其比值。

最高波动的用例如下。

| 用例 | 正式 CV | 复测 CV |
|---|---:|---:|
| `B/append_all/vector/unique_int/N0/n9/exact_request//` | 33.3% | 1.7% |
| `B/append_all/llvm/unique_int/N8/n9/exact_request//` | 28.4% | 1.5% |
| `B/append_all/vector/u64/N0/n256/exact_request//` | 28.2% | 1.3% |
| `B/append_all/small/unique_int/N8/n4/none//` | 26.9% | 2.3% |
| `B/append_all/llvm/unique_int/N8/n9/none//` | 25.8% | 1.1% |
| `B/append_all/std/unique_int/N0/n9/exact_request//` | 24.4% | 1.1% |
| `B/append_all/llvm/int/N8/n128/none//` | 24.1% | 12.4% |
| `B/append_all/llvm/blob64/N8/n9/exact_request//` | 22.8% | 10.4% |


接近底噪的用例包含 `reserve_noop` 4 组。

延迟采样与对象操作计数独立。字符串和 unique_ptr 的端到端追加包含元素自身的分配。
本轮验证范围为当前夹具、单机和已执行代码。

## 值得验证的假设

1. 对平凡元素做同容量、同初始存储模式的堆增长复测，分别控制增长因子、分配器与搬迁策略。
2. 对比非空 Inline 源移入非空 Inline、空 Inline 和堆目标。元素计数可定位额外构造，任何优化均需保留间接所有权回归。
3. 分析容量足够时的拷贝赋值，区分暂存、旧目标销毁和能否复用容量的贡献。
4. 分别分析固定对象数和固定对象字节预算。用独立的计数器夹具分离框架初始化，再检验布局差异。

## 数据路径

`raw_index.md` 索引 smoke、正式和复测的原始 JSON。`benchmark_summary.csv` 为主表，
`operation_counts.csv`、`capacity_growth.csv`、`object_layout.csv`、`string_layout.csv` 为独立诊断表。
`recheck_summary.csv` 保存复测汇总。`catalog.csv` 记录所有夹具及计时范围。
