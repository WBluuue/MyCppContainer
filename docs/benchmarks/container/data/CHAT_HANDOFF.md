# MyCppContainer 基线性能分析交接

这是 C++20 容器实验库，已实现 Vector、UniquePtr 和 SmallVector。本包记录改变容器算法以前的测量基线。
HEAD 为 `97f239db7d91329cbe602bdc31d03d6656dd28b4`。`git_baseline.txt` 记录与 `smallvector-baseline` 的关系。

## 环境和测量范围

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

默认 SBO 容量两方均为 8。共 844 组 × 5 次，另有 56 组独立进程复测。
Release 未启用 ASan/UBSan、LTO 或 `-march=native`。Google Benchmark 使用随机交错的重复采样。
主要指标是 CPU 中位数。端到端追加计入构造、追加和析构，隔离的扩容及拷贝/移动使用独立夹具。
赋值包含其内部旧目标清理，每个移动样本恢复源和目标。读取在等价数据上运行，并使用固定种子的随机索引。
详细编译参数和 CPU 拓扑见 `environment.txt`。
带泄漏检测的 ASan/UBSan 基准验证了 844 个夹具，50 个 smoke 用例成功，无 Sanitizer 诊断。

## 四容器和布局

`std::vector` 与自制 `Vector` 使用堆存储。当前 libstdc++ 可以复用足够的目标容量，自制 Vector 拷贝赋值使用独立副本。
两种 SmallVector 都采用 SBO，拷贝后的存储模式和容量可不同。自制版为避免目标析构间接销毁源，对非空 Inline 到非空 Inline 的移动使用暂存。
LLVM 的平凡元素可用 `grow_pod`，堆上有 `realloc` 分支。非平凡元素走逐元素操作。

| 容器 | sizeof / alignof（int） | 初始容量 | int 自然增长路径 |
|---|---:|---:|---|
| std::vector | 24 / 8 B | 0 | 0 → 1 → 2 → 4 → 8 → 16 → … → 4096 |
| Vector | 24 / 8 B | 0 | 0 → 1 → 2 → 4 → 8 → 16 → … → 4096 |
| SmallVector | 56 / 8 B | 8 | 8 → 16 → 32 → 64 → 128 → 256 → … → 4096 |
| LLVM SmallVector | 48 / 8 B | 8 | 8 → 17 → 35 → 71 → 143 → 287 → … → 4607 |

## 核心采样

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

CPU 中位数，ns/op。¹ 同元素量对照可能有不同初始存储模式。* 波动组。† 极短用例。
下面的访问单位为 ns/element，密度单位为 ns/object。

| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |
|---|---|---:|---:|---:|---:|
| 顺序下标 | u64 · 4096 | 0.100 | 0.099 | 0.099 | 0.099 |
| range-for | u64 · 4096 | 0.099 | 0.099 | 0.099 | 0.099 |
| 裸指针 | u64 · 4096 | 0.098 | 0.098 | 0.098 | 0.099 |
| 随机索引 | u64 · 4096 | 0.201 | 0.202 | 0.197 | 0.199 |
| 大规模随机索引 | u64 · 262144 | 0.539 | 0.541 | 0.543 | 0.526 |

| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |
|---|---|---:|---:|---:|---:|
| 4096 个空容器 | u64 · 0 | 0.38 | 0.21 | 0.26 | 0.25 |
| 4096 个小容器 | u64 · 4 | 1.40 | 1.17 | 1.26 | 1.15 |
| 4096 个混合容器 | u64 · 0 | 1.55 | 1.41 | 1.68 | 1.65 |
| 约 1 MiB 对象数组 | u64 · 4 | 1.35 | 1.23 | 1.22 | 1.15 |

- 追加 4 个 int 的完整生命周期，Vector / 自制 SmallVector，中位数为 **26 / 4.96 ns/op**，比值 5.24。
- 自制 SmallVector 完整生命周期，追加 9 个 / 8 个 int，中位数为 **14.3 / 7.04 ns/op**，比值 2.03。 复测中位数为 14.3 和 6.95。
- Vector 追加 64 个 int，完整生命周期含自然增长 / 含一次 reserve，中位数为 **70.6 / 30.7 ns/op**，比值 2.30。
- 32 个 64 字节元素装满后的 Heap → Heap 单次追加，自制 / LLVM，中位数为 **65.3 / 65.5 ns/op**，比值 1.00。
- 已有足够容量的 64 元素拷贝赋值，自制 / LLVM，中位数为 **30.8 / 22.5 ns/op**，比值 1.37。
- 双方均为非空 Inline 的移动赋值，自制 / LLVM，中位数为 **22.9 / 20.5 ns/op**，比值 1.12。 复测中位数为 23.6 和 20.5。
- 自制 SmallVector 顺序下标 / 裸指针扫描，中位数为 **0.0985 / 0.0984 ns/element**，比值 1.00。 复测中位数为 0.0947 和 0.0953。
- 扫描 4096 个各含 4 个 u64 的容器，Vector / 自制 SmallVector，中位数为 **1.17 / 1.26 ns/object**，比值 0.93。 复测中位数为 1.14 和 1.24。

## 对象计数和异常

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

## 相关源码和汇编

下面摘自自制 SmallVector 的所有权转移和搬迁路径。

```cpp
    void assign_move(SmallVector& other) noexcept(nothrow_inline_move)
    {
        if(!other.is_inline())
        {
            // Old target elements may own the source container.
            replace_with_heap(other.detach_heap());
            return;
        }

        if(is_inline() && !empty() && !other.empty())
        {
            SmallVector staged(std::move(other));
            reset_inline();
            size_=move_inline_elements(staged);
            return;
        }
    // …
    void relocate_to_heap(T* newData)
    {
        std::size_t i=0;
        try
        {
            for(;i<size_;i++)
            {
                Trait::construct(alloc,newData+i,std::move_if_noexcept(*element_ptr(i)));
            }
        }
        catch(...)
```

`lab_sum_small_index`

```asm
11680d:	48 39 fa             	cmp    %rdi,%rdx
116812:	48 83 fe 01          	cmp    $0x1,%rsi
116840:	f3 0f 6f 10          	movdqu (%rax),%xmm2
116848:	66 0f d4 c2          	paddq  %xmm2,%xmm0
11684c:	48 39 c1             	cmp    %rax,%rcx
11685d:	66 0f d4 c1          	paddq  %xmm1,%xmm0
```

`lab_append_small`

```asm
116a2e:	e8 dd 6a ef ff       	call   d510 <operator new(unsigned long)@plt>
116aa0:	f3 0f 6f 04 07       	movdqu (%rdi,%rax,1),%xmm0
116aa5:	41 0f 11 04 01       	movups %xmm0,(%r9,%rax,1)
116ad9:	e8 d2 65 ef ff       	call   d0b0 <operator delete(void*, unsigned long)@plt>
```

`lab_append_vector`

```asm
116c42:	e8 c9 68 ef ff       	call   d510 <operator new(unsigned long)@plt>
116ca0:	f3 0f 6f 04 07       	movdqu (%rdi,%rax,1),%xmm0
116ca5:	41 0f 11 04 00       	movups %xmm0,(%r8,%rax,1)
116cd9:	e8 d2 63 ef ff       	call   d0b0 <operator delete(void*, unsigned long)@plt>
116d20:	e8 eb 67 ef ff       	call   d510 <operator new(unsigned long)@plt>
```

`lab_append_llvm`

```asm
116d86:	39 57 0c             	cmp    %edx,0xc(%rdi)
116da0:	e9 3b e3 f7 ff       	jmp    950e0 <llvm::SmallVectorTemplateBase<unsigned long, true>::growAndPushBack(unsigned long)>
```

`LLVM grow_pod`

```asm
88cf23:	ff 15 a7 d0 c0 09    	call   *0x9c0d0a7(%rip)        # a499fd0 <realloc@GLIBC_2.2.5>
88cf5b:	ff 15 27 4c c1 09    	call   *0x9c14c27(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
88cf7f:	ff 15 bb e7 c0 09    	call   *0x9c0e7bb(%rip)        # a49b740 <__memcpy_chk@GLIBC_2.3.4>
88cf9f:	ff 15 e3 4b c1 09    	call   *0x9c14be3(%rip)        # a4a1b88 <malloc@GLIBC_2.2.5>
88cfe4:	ff 15 56 e7 c0 09    	call   *0x9c0e756(%rip)        # a49b740 <__memcpy_chk@GLIBC_2.3.4>
88cff8:	e8 d3 f8 ff ff       	call   88c8d0 <_ZN4llvm15SmallVectorBaseImE13mallocForGrowEPvmmRm@@LLVM_23.1+0x80>
```


汇编确认特定编译的分支、SIMD 循环与调用。计时差距仍需控制变量实验归因。

## perf 及未完成项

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

实际分配 API 调用次数、独占机器或冷缓存复测、跨编译器复现未采样。
若有事件未成功读取，按 `perf_results.txt` 中的权限、可用性和复用诊断判断。

## 建议深入的问题

1. 对平凡元素做同容量、同初始存储模式的堆增长复测，分别控制增长因子、分配器与搬迁策略。
2. 对比非空 Inline 源移入非空 Inline、空 Inline 和堆目标。元素计数可定位额外构造，任何优化均需保留间接所有权回归。
3. 分析容量足够时的拷贝赋值，区分暂存、旧目标销毁和能否复用容量的贡献。
4. 分别分析固定对象数和固定对象字节预算。用独立的计数器夹具分离框架初始化，再检验布局差异。

请按 `benchmark_summary.csv` 的 `timing_scope`、`source_mode`、`target_mode` 和 `inline_capacity` 分组，
先用 `recheck_summary.csv` 校验小差异方向，再用 `operation_counts.csv` 检查搬迁次数。
区分数据验证、实现中的可见路径和仍待验证的假设。

## 数据索引

- `raw/baseline.json` 正式原始重复，`raw/recheck.json` 较长复测，`raw/smoke.json` 四容器 smoke。
- `benchmark_summary.csv`、`recheck_summary.csv` 和 `catalog.csv` 提供结构化计时和用例。
- `operation_counts.csv`、`capacity_growth.csv`、`object_layout.csv` 和 `string_layout.csv` 保存独立诊断。
- `perf_results.txt`、`assembly_notes.md`、`environment.txt` 和 `methodology.md` 提供复查依据。
- `source_manifest.sha256` 记录编译时的核心和基准源码指纹。
- `benchmark_report.md` 为完整分析，`correctness.txt` 为本轮正确性结果。
