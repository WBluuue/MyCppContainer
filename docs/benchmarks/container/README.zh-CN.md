# 容器 Benchmark 基线

[English](README.md) | [简体中文](README.zh-CN.md)

[Benchmark 总索引](../README.zh-CN.md) · [分配器研究](../allocator/README.zh-CN.md)

## 摘要

本研究在同一个 Release 可执行文件中对照四种 C++20 容器。小规模追加能利用
Inline Storage（内联存储）避免容器堆分配，相比项目的纯堆 Vector 有明显端到端优势。
优势随操作而变。对预热目标重复拷贝赋值时，能复用容量的实现更快。在测得的
4,096 元素场景中，四种容器的顺序访问吞吐接近。

正式测量于 2026 年 12 月 4 日进行，覆盖 **844 个用例，每例五次**。另有 **56 个用例，
每例五次**的独立复测。容器和测试源码由 `smallvector-baseline` 指向的
`97f239db7d91329cbe602bdc31d03d6656dd28b4` 标识。实验当时工作树中的 Benchmark
源码由哈希清单标识。发布时以原始 JSON 核验数据，沿用已有正式测量。
[数据与来源索引](data/README.md)

## 实验环境

| 项目 | 记录值 |
| --- | --- |
| CPU 与亲和性 | Intel Core i9-14900HX，绑定 P 核逻辑 CPU 6，SMT 兄弟线程为 CPU 7 |
| 系统 | Arch Linux，内核 6.18.64-1-lts，x86-64 |
| 工具链 | GCC 16.2.1、libstdc++ 16、C++20、`-O3 -DNDEBUG` |
| Benchmark 依赖 | Google Benchmark 1.9.4、LLVM 23.1.5 |
| 缓存与电源 | 选用核心有 48 KiB L1D 和 2 MiB L2，共享 36 MiB L3，调频策略为 `powersave` |

正式计时采用默认 Release 优化，未启用 Sanitizer、LTO 或 `-march=native`。
链接的 LLVM 二进制库可能使用不同编译选项。
[CMake 配置、CPU 拓扑及命令记录](data/environment.txt)

## 对照实现

| 实现 | 与本研究相关的存储和赋值行为 |
| --- | --- |
| `std::vector`（libstdc++） | 使用堆存储。目标有足够容量时，拷贝赋值可复用目标缓冲区。 |
| `mycppcontainer::Vector` | 通过 `std::allocator<T>` 使用堆存储。拷贝赋值先构造独立副本，再转移所有权。 |
| `mycppcontainer::SmallVector` | 内联容量不足时溢出到堆。拷贝时，元素数在内联容量内则用内联存储。拷贝赋值先准备独立副本，目标已有内联元素的内联移动赋值也可能需要临时存储，以保护被目标间接拥有的源。 |
| `llvm::SmallVector` | 内联容量不足时使用堆。可复用目标存储和容量，包括堆模式目标接收较小的值。完整异常安全超出 LLVM SmallVector 的范围。 |

除特别说明外，SBO 对照使用 `N=8`。相同的拷贝赋值在两个 SmallVector 中可能得到
不同的目标容量与存储模式，具体工作和接口契约也随之变化。
[本项目 SmallVector](../../../include/mycppcontainer/small_vector.hpp) ·
[LLVM SmallVector](https://github.com/llvm/llvm-project/blob/main/llvm/include/llvm/ADT/SmallVector.h)

## 实验方法

适用的实现共用模板化用例准备并验证输入。端到端追加包含构造、增长和析构。
单独测量增长、拷贝或移动时，每批准备 16 个独立用例，准备和最终清理在计时区间外。
赋值计入操作符对旧目标执行的工作。重复拷贝赋值先预热目标，再从同一源赋值。
读取用例使用相同输入值和固定的随机访问排列。
[计时边界与用例细节](methodology.zh-CN.md)

每例预热后随机交错测量五次，取 CPU 时间中位数。图表中的误差条为正负一个样本
标准差，空心菱形表示变异系数（CV）大于 10%。每批时间仅除以一次操作数。
顺序和随机扫描使用 ns/element，密度扫描使用 ns/object。折线图的采样点等距。
CSV 速度比在匹配分组内按「对照耗时 / 候选耗时」计算，大于 1 表示候选更快。
复测结果单独保存。[已核验汇总](data/benchmark_summary.csv)

## SBO、reserve 与增长

![自然追加 int 时跨越内联容量](figures/a-small-append.svg)

追加四个 `int` 的端到端耗时，MyCppContainer SmallVector 为 **4.96 ns**，项目的
Vector 为 **25.98 ns**，该用例速度比为 **5.24×**。LLVM 为 **3.95 ns**。
项目 SmallVector 从八个元素的 **7.04 ns** 增至九个元素的 **14.3 ns**。
这些值对应不同元素数的完整追加过程。单独扩容实验控制初始存储状态。

![自然增长与预留容量后的追加](figures/b-reserve.svg)

Vector 自然追加 64 个 `int` 用时 **70.58 ns**，一次 reserve 后追加用时 **30.73 ns**，
约为原耗时的 **43.5%**。同规模把 reserve 计入时，本项目 SmallVector 为
**40.88 ns**，`std::vector` 为 **31.07 ns**。存储与容量策略影响了各组完成的工作。
本机观察到项目 SmallVector 的自然容量为 `8 → 16 → 32`，LLVM 为 `8 → 17 → 35`。
部分 LLVM 自然追加用例波动较高，128 元素的正式 CV 为 24.1%，复测为 12.4%。
[容量轨迹](data/capacity_growth.csv) · [复测](data/recheck_summary.csv)

![不同内联容量下的单次溢出](figures/c-inline-overflow.svg)

每一点是在内联存储已满时执行一次追加。用例和计时器仍有残余开销。采样曲线的形状
不足以给出渐进复杂度或分离出单次搬迁的成本。

## 拷贝与移动

![三种元素类型的重复拷贝赋值](figures/d-copy-assignment.svg)

重复拷贝赋值 64 个 `int` 的中位数，`std::vector` 为 **2.94 ns**，Vector 为
**10.13 ns**，项目 SmallVector 为 **12.06 ns**，LLVM 为 **3.20 ns**。对于 64 个
64 B 平凡元素，本项目和 LLVM 的 SBO 容器分别为 **56.52 ns** 和 **25.91 ns**。
复用容量的路径直接使用已有目标缓冲区，两种本地实现先构造独立副本。
长字符串还可能包含元素自身的内存分配，这些成本没有单独拆测。

![按初始存储模式区分的移动构造和赋值](figures/e-moves.svg)

向非空内联目标移动赋值四个 `int`，项目 SmallVector 为 **22.9 ns**，LLVM 为
**20.5 ns**。延长采样的复测分别为 **23.6 ns** 和 **20.5 ns**。本项目在旧目标元素
存活时暂存输入，防止因销毁目标而使间接拥有的源失效。堆源走所有权转移路径。
图表使用普通 `int` 用例。

## 非平凡元素的追加

![短字符串和长字符串的自然追加与预留追加](figures/i-string-append.svg)

两组元素均为 `std::string`，字符串长度分别为 8 和 128。观察到短字符串的字符
位于字符串对象内部。容器 SBO 控制字符串对象的存储，字符串 SSO 控制字符的存储。
自然追加 64 个短字符串时，项目 Vector 与 `std::vector` 的中位数为 **428.54 ns**
和 **208.16 ns**，提前 reserve 后为 **282.96 ns** 和 **101.93 ns**。预留后仍有差距，
值得在独立实验中分析无需增长的追加路径。用例也覆盖仅可移动的对象所有权，所指对象
的分配独立于容器分配。[字符串布局观察](data/string_layout.csv)

## 顺序与随机访问

![顺序和打乱的索引访问，单位 ns/element](figures/f-access.svg)

对于 4,096 个 `uint64_t`，四种实现的顺序 `operator[]` 中位数在
**0.098–0.100 ns/element** 左右，打乱索引为 **0.197–0.202 ns/element** 左右。
这是重复扫描与求和的吞吐数据，索引准备位于计时循环外。

## 对象布局与缓存行为

![容器对象大小与内联容量](figures/g-object-size.svg)

对于 `int`（SBO 的 `N=8`），`std::vector`、Vector、项目 SmallVector 和 LLVM
SmallVector 的对象大小依次为 **24 B**、**24 B**、**56 B** 和 **48 B**。本项目 SBO
使用 `size_t` 元数据。在本平台上，LLVM 对图中类型使用 32 位 size 和 capacity。
`sizeof` 包括内联存储和 padding。[完整布局表](data/object_layout.csv)

![固定对象数与固定预算的小容器扫描](figures/h-density.svg)

扫描 4,096 个分别持有四个值的容器，Vector 为 **1.17 ns/object**，SmallVector 为
**1.26 ns/object**。改成约 1 MiB 的容器对象数组，两者分别为 **1.23** 和
**1.22 ns/object**。第二组固定数组体积，容器数量因对象大小而变，外部堆缓冲区
位于预算之外。内联存储既能减少间接访问，也会改变对象密度。扫描不同 `N` 会同时
改变这两点，无法单独归因于 cache miss。

## 元素操作计数

独立的非计时 Probe 实验记录非平凡元素的操作。以四个源元素和两个存活目标元素为例：

| 赋值场景 | MyCppContainer SmallVector | LLVM SmallVector |
| --- | --- | --- |
| 内联 → 非空内联 | 8 次移动构造 | 2 次移动构造、2 次移动赋值 |
| 内联 → 堆 | 4 次移动构造，目标变为内联 | 2 次移动构造、2 次移动赋值，目标保留堆存储 |

首次溢出时有八个存活元素。若 Probe 移动构造可能抛异常且可拷贝，本项目的实现
拷贝八个值。nothrow 移动变体则移动全部八个值。这些计数说明走了哪条源码路径，
无法预测 `int` 用例的指令数。[带存储模式的计数表](data/operation_counts.csv)

## 汇编与硬件计数器

Release 的 `uint64_t` 求和探针中，SmallVector 下标和裸指针循环均出现 SIMD。
下标入口进入循环前仍比较地址，热循环没有独立的 `std::launder` 调用。本项目
的追加探针包含内联 SIMD 搬迁循环。LLVM 的 POD 路径调用链接库里的 `grow_pod`，
其中有分配、`realloc` 和拷贝分支。这些结果识别了可用路径。
[反汇编和符号](data/assembly_notes.md)

全部 18 组 `perf stat` 事件在 core PMU 上完成。计数覆盖整个进程，包括启动、
校准、框架和用例准备，缺少可用于目标操作 cycles/op 的分母。稳定的汇编探针可能
与部分注册用例的热循环不同。[perf 命令与计数](data/perf_results.txt)

## 限制与验证

54 个正式用例的 CV 超过 10%。四个无操作 reserve 用例低于 1 ns/op，对应的速度比
留空。部分结果有延长采样的复测。本研究只测一台机器，数据已预热，启用了调频，
SMT 兄弟线程可用。容量和指针变化只能推断容器的堆获取或增长事件，实验未拦截
全部底层分配与释放 API。

测量阶段的 Debug、Release 及 ASan/UBSan（开启 LeakSanitizer）均通过
**206/206**。带 Sanitizer 的 Benchmark 通过用例验证和 50 项烟测。早期启用编译
警告的 Release 正确性构建在 `SmallVector<NoDefault, 3>` 路径发出两条
`-Warray-bounds`，原因尚待确认。发布时复跑了 Debug 全套与覆盖四种容器的
Release 烟测。[正确性记录](data/correctness.txt)

## 后续实验

可进一步分离批量搬迁与容量增长策略、分配器与元素存储、紧凑元数据与缓存密度的成本。
其他候选包括拷贝赋值复用容量、非平凡追加的代码生成、操作级硬件计数及 Release 警告
调查。原研究完成后转入 Pool Allocator，这些优化实验留待后续。

## 复现

从仓库根目录运行。需要 C++20 编译器、CMake、Ninja、LLVM 开发头文件及其 CMake
包，还有 Google Benchmark 1.9 或更高版本。`--fetch-benchmark` 允许下载固定的
v1.9.4。离线可用 `--benchmark-archive PATH`，自定义安装可用 `--llvm-dir` 和
`--benchmark-dir`。从其他目录调用 Python 脚本时，相对参数以调用目录为准。

### 重放公开数据

`data/` 中的公开输入保留了每次重复的脱敏 JSON。原始 ZIP 仍随本地测量记录保存。
以下命令将公开输入复制到临时目录、重建汇总并打包。

```sh
data=docs/benchmarks/container/data
results=$(mktemp -d)
cp -R "$data"/. "$results/"
cp docs/benchmarks/container/methodology.md "$results/"
python3 benchmarks/container/scripts/summarize.py "$results" --archive
python3 benchmarks/container/scripts/verify_results.py "$results"
diff --strip-trailing-cr "$results/benchmark_summary.csv" "$data/benchmark_summary.csv"
diff --strip-trailing-cr "$results/recheck_summary.csv" "$data/recheck_summary.csv"
(cd "$results" && sha256sum -c mycppcontainer-baseline-results.zip.sha256)
```

[历史输入与测量源码校验](data/README.md) ·
[Benchmark 构建指南](../../../benchmarks/container/README.md) · [实验方法](methodology.zh-CN.md)

### 重新运行和绘图

```sh
python3 benchmarks/container/scripts/run_baseline.py --fetch-benchmark \
  --result-dir benchmarks/container/results/baseline-repeat

python3 benchmarks/container/scripts/verify_results.py benchmarks/container/results/baseline-repeat
```

Runner 配置并构建 Release，验证用例，运行覆盖四种容器的烟测，输出 JSON 和 CSV，默认重复五次。可添加
`--filter '^B/append_all/.*int/N[08]/n9/none'` 缩小运行范围，`--cpu N` 绑定到允许的
逻辑 CPU，或用 `--no-perf` 跳过不可用的计数器。每次使用新的输出目录。
完整绘图需要覆盖各图所用的全部用例。

```sh
python3 -m venv build/benchmark-plot-venv
build/benchmark-plot-venv/bin/python -m pip install 'matplotlib==3.10.8'
build/benchmark-plot-venv/bin/python benchmarks/container/scripts/plot_results.py \
  --input-dir docs/benchmarks/container/data \
  --output-dir benchmarks/container/results/figures
```

完整复跑后可改用 `--input-dir benchmarks/container/results/baseline-repeat` 绘图。
[构建配置](../../../benchmarks/CMakeLists.txt) ·
[Runner](../../../benchmarks/container/scripts/run_baseline.py) ·
[绘图脚本](../../../benchmarks/container/scripts/plot_results.py)
