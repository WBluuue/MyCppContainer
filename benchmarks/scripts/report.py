"""Generate the baseline report and compact ChatGPT handoff from measured data."""
from collections import Counter
from pathlib import Path
import re

from summarize import CACHE, READ, TIMING, CONTAINERS, LABELS, csv_rows, observations, operations_table, table

ROOT = Path(__file__).resolve().parents[2]


def layout_and_growth(output):
    layouts = csv_rows(output / "object_layout.csv")
    growth = csv_rows(output / "capacity_growth.csv")
    lines = ["| 容器 | sizeof / alignof（int） | 初始容量 | int 自然增长路径 |",
             "|---|---:|---:|---|"]
    for name in CONTAINERS:
        row = next(r for r in layouts if r["container"] == name and r["element_type"] == "int"
                   and r["inline_capacity"] in {"0", "8"})
        seq = [r["new_capacity"] for r in growth if r["container"] == name and r["element_type"] == "int"
               and r["policy"] == "natural"]
        path = " → ".join(seq[:6]) + f" → … → {seq[-1]}"
        lines.append(f'| {LABELS[name]} | {row["container_size"]} / {row["container_alignment"]} B | '
                     f'{row["initial_capacity"]} | {path} |')
    return "\n".join(lines)


def source_excerpt(path, marker, length):
    lines = (ROOT / path).read_text().splitlines()
    start = next((i for i, line in enumerate(lines) if marker in line), None)
    return "\n".join(lines[start:start + length]) if start is not None else "// 当前源码未找到该入口。"


def assembly_excerpt(output):
    notes = (output / "assembly_notes.md").read_text()
    excerpts = []
    for symbol, pattern in [
        ("lab_sum_small_index", r"cmp|movdqu|paddq"),
        ("lab_append_small", r"operator new|operator delete|movdqu|movups"),
        ("lab_append_vector", r"operator new|operator delete|movdqu|movups"),
        ("lab_append_llvm", r"cmp|growAndPushBack|grow_pod"),
        ("LLVM grow_pod", r"malloc|realloc|memcpy|memmove"),
    ]:
        section = re.search(rf"^## {re.escape(symbol)}\n(.*?)(?=^## |\Z)", notes, re.M | re.S)
        if section:
            lines = [line.strip() for line in section[1].splitlines() if re.search(pattern, line)]
            if lines:
                excerpts += [f"`{symbol}`", "", "```asm", *lines[:6], "```", ""]
    return "\n".join(excerpts) or "未提取可阅读的反汇编片段。"


def context(output):
    env = (output / "environment.txt").read_text()
    selected_fields = [
        r"^Model name:\s*(.*)$", r"^(Linux \S+ \S+ GNU/Linux)$", r"^(Google Benchmark .+)$",
        r"^(LLVM [0-9.]+)$", r"^(libstdc\+\+ .+|libc\+\+ .+)$", r"^(Affinity command: .+)$",
        r"^(Logical siblings: .+)$", r"^(Governor: .+)$", r"^L1d\s+.*$", r"^L2\s+.*$", r"^L3\s+.*$",
        r"^(c\+\+ \(.+)$", r"^(cmake version .+)$",
    ]
    lines = []
    for pattern in selected_fields:
        match = re.search(pattern, env, re.M)
        if match:
            lines.append(match[1] if match.lastindex else match[0])
    return "\n".join(lines)


def perf_summary(output):
    raw = (output / "perf_results.txt").read_text()
    if "exit=" not in raw:
        return raw.strip()[:400]
    blocks = re.split(r"\n([a-z_]+)\n\$ ", raw)
    groups = [(blocks[i], blocks[i + 1]) for i in range(1, len(blocks) - 1, 2)]
    ok = sum("exit=0" in block for _, block in groups)
    rows = []
    for name, block in groups:
        if "exit=0" in block and "/cycles/u" in block:
            cycles = re.search(r"^\s*([\d,]+)\s+\S*/cycles/u", block, re.M)
            instructions = re.search(r"^\s*([\d,]+)\s+\S*/instructions/u", block, re.M)
            if cycles and instructions:
                rows.append(f"| {name} | {cycles[1]} | {instructions[1]} |")
    lines = [
        f"`perf stat` 运行了 {len(groups)} 个用例/事件组，{ok} 个命令成功。",
        "每组重复三次。以下为进程级用户态计数，含初始化、校准和暂停计时阶段。"
        "事件可用性和复用比例见 `perf_results.txt`。",
    ]
    if rows:
        lines += ["", "| 单独进程的用例 | cycles | instructions |", "|---|---:|---:|", *rows, "",
                  "进程迭代数会随校准变化，因此不从这些总量计算单次操作的计数。"]
    else:
        errors = [line for line in raw.splitlines()
                  if re.search(r"permission|not supported|not counted|not permitted|error:", line, re.I)]
        if errors:
            lines += ["", *[f"- {line.strip()}" for line in errors[:8]]]
    return "\n".join(lines)


def write_reports(output, rows, recheck, repetitions):
    hash_lines = (output / "git_baseline.txt").read_text().splitlines()
    head = next((line for line in hash_lines if re.fullmatch(r"[a-f0-9]{40,64}", line)), "unavailable")
    correctness = (output / "correctness.txt").read_text()
    results = "\n".join(line for line in correctness.splitlines() if re.match(r"^(debug|release|sanitized):", line))
    if not results:
        results = correctness.strip()
    warnings = [line for line in correctness.splitlines() if "warning:" in line]
    warning_detail = "\n".join(warnings) if warnings else "无附加编译诊断。"
    instrumented = output / "benchmark_smoke_sanitized.txt"
    fixture_review = (instrumented.read_text().splitlines()[0] if instrumented.is_file()
                      else "本次结果目录未附带 Benchmark Sanitizer smoke 记录。")
    experiments = "，".join(f"{exp} {n} 组" for exp, n in sorted(Counter(r["experiment"] for r in rows).items()))
    observation, instability = observations(rows, recheck, output)
    perf = perf_summary(output)
    layout = layout_and_growth(output)
    counts = operations_table(csv_rows(output / "operation_counts.csv"))
    string_layout = csv_rows(output / "string_layout.csv")
    strings = "、".join(f'{r["length"]} 字符（data 位于对象{"内" if r["data_inside_string_object"] == "1" else "外"}）'
                       for r in string_layout)
    timing = table(rows, TIMING)
    access = table(rows, READ, 3)
    density = table(rows, CACHE)
    caveats = """堆接管、增长和地址变化为独立观测。分配列采用容量或所有权轨迹推导的存储增长/接管事件。
`malloc`、`realloc`、`free` 和 `new/delete` 的实际调用次数未采集。
本轮保留了 `SmallVector` 的异常安全和间接所有权语义。"""
    priorities = """1. 对平凡元素做同容量、同初始存储模式的堆增长复测，分别控制增长因子、分配器与搬迁策略。
2. 对比非空 Inline 源移入非空 Inline、空 Inline 和堆目标。元素计数可定位额外构造，任何优化均需保留间接所有权回归。
3. 分析容量足够时的拷贝赋值，区分暂存、旧目标销毁和能否复用容量的贡献。
4. 分别分析固定对象数和固定对象字节预算。用独立的计数器夹具分离框架初始化，再检验布局差异。"""
    report = f"""# MyCppContainer 基线性能报告

## 执行摘要

源码基线为 `{head}`。Tag 和工作区信息见 `git_baseline.txt`、`environment.txt`。
采集 **{len(rows)} 个用例 × {repetitions} 次**正式样本，另有 {len(recheck)} 个用例独立进程复测。
计时按实验分布为 {experiments}。布局、对象操作及容量轨迹由独立运行产生。

{observation}

## 环境和正确性

```text
{context(output)}
{results}
```

附加警告检查记录如下。

```text
{warning_detail}
```

完整编译参数、CPU/Cache/NUMA、内存、绑定、依赖版本及动态链接记录见 `environment.txt`。
{fixture_review}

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

{timing}

单位 ns/op。¹ 同元素量对照可能跨存储模式。* CV > 10%。† 低于 1 ns/op，接近计时底噪。

## 存储、对象操作和分配

{layout}

整数对象的其他字节包含元数据与填充。当前字符串布局为 {strings}。
对象操作计数以被测操作完成为界，排除了夹具最终析构。探针的可抛移动签名与非抛签名分别采集。

{counts}

{caveats}

## 访问和密度

{access}

单位 ns/element。

{density}

单位 ns/object。1 MiB 为对象数组预算，容器外部堆存储单独存在。

## perf 和汇编

{perf}

`assembly_notes.md` 保存同一 Release 配置下的局部汇编。独立求和与追加入口用于检查代码形状。
实际延迟仍受用例代码生成、容量轨迹和分配器影响。

## 波动和局限

{instability}

延迟采样与对象操作计数独立。字符串和 unique_ptr 的端到端追加包含元素自身的分配。
本轮验证范围为当前夹具、单机和已执行代码。

## 值得验证的假设

{priorities}

## 数据路径

`raw_index.md` 索引 smoke、正式和复测的原始 JSON。`benchmark_summary.csv` 为主表，
`operation_counts.csv`、`capacity_growth.csv`、`object_layout.csv`、`string_layout.csv` 为独立诊断表。
`recheck_summary.csv` 保存复测汇总。`catalog.csv` 记录所有夹具及计时范围。
"""
    (output / "benchmark_report.md").write_text(report)

    source = source_excerpt("include/mycppcontainer/small_vector.hpp", "void assign_move(", 16)
    relocation = source_excerpt("include/mycppcontainer/small_vector.hpp", "void relocate_to_heap(", 11)
    handoff = f"""# MyCppContainer 基线性能分析交接

这是 C++20 容器实验库，已实现 Vector、UniquePtr 和 SmallVector。本包记录改变容器算法以前的测量基线。
HEAD 为 `{head}`。`git_baseline.txt` 记录与 `smallvector-baseline` 的关系。

## 环境和测量范围

```text
{context(output)}
{results}
```

默认 SBO 容量两方均为 8。共 {len(rows)} 组 × {repetitions} 次，另有 {len(recheck)} 组独立进程复测。
Release 未启用 ASan/UBSan、LTO 或 `-march=native`。Google Benchmark 使用随机交错的重复采样。
主要指标是 CPU 中位数。端到端追加计入构造、追加和析构，隔离的扩容及拷贝/移动使用独立夹具。
赋值包含其内部旧目标清理，每个移动样本恢复源和目标。读取在等价数据上运行，并使用固定种子的随机索引。
详细编译参数和 CPU 拓扑见 `environment.txt`。
{fixture_review}

## 四容器和布局

`std::vector` 与自制 `Vector` 使用堆存储。当前 libstdc++ 可以复用足够的目标容量，自制 Vector 拷贝赋值使用独立副本。
两种 SmallVector 都采用 SBO，拷贝后的存储模式和容量可不同。自制版为避免目标析构间接销毁源，对非空 Inline 到非空 Inline 的移动使用暂存。
LLVM 的平凡元素可用 `grow_pod`，堆上有 `realloc` 分支。非平凡元素走逐元素操作。

{layout}

## 核心采样

{timing}

CPU 中位数，ns/op。¹ 同元素量对照可能有不同初始存储模式。* 波动组。† 极短用例。
下面的访问单位为 ns/element，密度单位为 ns/object。

{access}

{density}

{observation}

## 对象计数和异常

{counts}

{caveats}

{instability}

## 相关源码和汇编

下面摘自自制 SmallVector 的所有权转移和搬迁路径。

```cpp
{source}
    // …
{relocation}
```

{assembly_excerpt(output)}

汇编确认特定编译的分支、SIMD 循环与调用。计时差距仍需控制变量实验归因。

## perf 及未完成项

{perf}

实际分配 API 调用次数、独占机器或冷缓存复测、跨编译器复现未采样。
若有事件未成功读取，按 `perf_results.txt` 中的权限、可用性和复用诊断判断。

## 建议深入的问题

{priorities}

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
"""
    (output / "CHAT_HANDOFF.md").write_text(handoff)
