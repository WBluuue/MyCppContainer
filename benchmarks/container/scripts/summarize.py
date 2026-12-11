"""Turn unaggregated Google Benchmark samples into comparable data and reports."""
import argparse
import csv
import hashlib
import json
from pathlib import Path
import re
import statistics
import zipfile
from collections import Counter, defaultdict

TIME_NS = {"ns": 1, "us": 1e3, "ms": 1e6, "s": 1e9}
LABELS = {"std": "std::vector", "vector": "Vector", "small": "SmallVector", "llvm": "LLVM SmallVector"}
CONTAINERS = tuple(LABELS)
CV_LIMIT = 0.10


def csv_rows(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def save_csv(path, rows):
    if not rows:
        raise ValueError(f"No data for {path.name}")
    with path.open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=rows[0].keys())
        writer.writeheader()
        writer.writerows(rows)


def raw_samples(path):
    groups = defaultdict(list)
    report = json.loads(path.read_text())
    for b in report["benchmarks"]:
        if b.get("run_type", "iteration") == "iteration":
            groups[b["run_name"]].append(b)
    return groups


def cv(values):
    return statistics.stdev(values) / statistics.mean(values) if len(values) > 1 and statistics.mean(values) else 0


def noisy_names(path, excluded):
    groups = raw_samples(path)
    scored = [(cv([b["cpu_time"] * TIME_NS[b["time_unit"]] for b in samples]), name)
              for name, samples in groups.items() if name not in excluded]
    return [name for variation, name in sorted(scored, reverse=True)[:12] if variation > CV_LIMIT]


def case_rows(path, catalog, repetitions):
    rows = []
    for name, samples in raw_samples(path).items():
        case = catalog[name]
        batch = int(case["batch"])
        if len(samples) != repetitions or sorted(x["repetition_index"] for x in samples) != list(range(repetitions)):
            raise ValueError(f"{name}: expected {repetitions} distinct repetitions, got {len(samples)}")
        times = [b["cpu_time"] * TIME_NS[b["time_unit"]] / batch for b in samples]
        wall = [b["real_time"] * TIME_NS[b["time_unit"]] / batch for b in samples]
        elements = samples[0].get("elements_per_op")
        objects = samples[0].get("objects_per_op")
        latency = statistics.median(times)
        rows.append({**case, "unit": "ns/op", "repetitions": len(times), "mean": statistics.mean(times),
                     "median": latency, "stddev": statistics.stdev(times), "cv": cv(times),
                     "wall_median_ns": statistics.median(wall),
                     "elements_per_op": elements, "ns_per_element": latency / elements if elements else None,
                     "objects_per_op": objects, "ns_per_object": latency / objects if objects else None,
                     "object_array_bytes": samples[0].get("object_array_bytes"),
                     "small_signal_lt_1ns": latency < 1, "unstable_cv_gt_10pct": cv(times) > CV_LIMIT,
                     "baseline_container": "", "comparison_unit": "", "speedup": None,
                     "std_over_vector": None, "vector_over_small": None, "llvm_over_small": None})
    return sorted(rows, key=lambda r: (r["experiment"], r["operation"], r["element_type"],
                                       int(r["element_count"]), int(r["inline_capacity"]), r["name"]))


def compare(rows):
    groups = defaultdict(dict)
    for row in rows:
        n = int(row["inline_capacity"])
        capacity_group = n if n not in {0, 8} else 8
        key = [row[field] for field in ("experiment", "operation", "element_type", "element_count",
                                       "reserve_policy", "timing_scope")]
        # Single-append fixtures compare equal numeric initial capacities within their storage mode.
        if row["experiment"] == "C":
            key.append(row["source_mode"])
        groups[(*key, capacity_group)][row["container"]] = row

    for cases in groups.values():
        baseline = next(iter(c for c in CONTAINERS if c in cases))
        budget = cases[baseline]["reserve_policy"] == "object_budget_1MiB"
        value_field = "ns_per_object" if budget else "median"
        median = {c: row[value_field] for c, row in cases.items() if not row["small_signal_lt_1ns"]}

        def ratio(a, b):
            return median[a] / median[b] if a in median and b in median and median[b] > 0 else None

        for container, row in cases.items():
            row.update(baseline_container=baseline, speedup=ratio(baseline, container),
                       comparison_unit="ns/object" if budget else "ns/op",
                       std_over_vector=ratio("std", "vector"), vector_over_small=ratio("vector", "small"),
                       llvm_over_small=ratio("llvm", "small"))


def table(rows, select, digits=2):
    lines = ["| 实验 | 元素 / 条件 | std::vector | Vector | SmallVector | LLVM SmallVector |",
             "|---|---|---:|---:|---:|---:|"]
    for label, op, kind, n, policy, field in select:
        match = {r["container"]: r for r in rows if r["operation"] == op and r["element_type"] == kind
                 and int(r["element_count"]) == n and r["reserve_policy"] == policy
                 and int(r["inline_capacity"]) in {0, 8}}
        if not match:
            continue
        values = []
        for c in CONTAINERS:
            if c not in match or match[c][field] is None:
                values.append("—")
                continue
            row = match[c]
            marker = (" *" if row["unstable_cv_gt_10pct"] else "") + (" †" if row["small_signal_lt_1ns"] else "")
            values.append(f"{row[field]:.{digits}f}{marker}")
        lines.append(f"| {label} | {kind} · {n} | " + " | ".join(values) + " |")
    return "\n".join(lines) if len(lines) > 2 else "本次 filter 未采样这些代表用例。"


def operations_table(rows):
    lines = ["| 操作 / 条件 | 容器 | 构造 | 拷贝构造 | 移动构造 | 拷贝赋值 | 移动赋值 | 析构 | 结果模式/容量 |",
             "|---|---|---:|---:|---:|---:|---:|---:|---|"]
    select = {("append_one", "full_inline"), ("copy_assign", "sufficient"),
              ("move_assign", "nonempty_target"), ("move_assign", "heap_target")}
    for row in rows:
        if (row["element_type"] != "probe_nothrow_move" or row["container"] not in {"small", "llvm"}
                or (row["operation"], row["scenario"]) not in select
                or row["request_or_source_size"] not in {"4", "8", "64"}):
            continue
        if row["scenario"] == "heap_target" and row["request_or_source_size"] == "64":
            continue
        counts = " | ".join(row[key] for key in ("construct", "copy_construct", "move_construct",
                                               "copy_assign", "move_assign", "destroy"))
        lines.append(f'| {row["operation"]} / {row["scenario"]} / {row["request_or_source_size"]} | '
                     f'{row["container"]} | {counts} | {row["target_mode_after"]}/{row["target_capacity_after"]} |')
    return "\n".join(lines)


def observations(rows, recheck, output):
    notes = []
    def pick(op, kind, n, policy, c):
        return next((r for r in rows if r["operation"] == op and r["element_type"] == kind
                     and int(r["element_count"]) == n and r["reserve_policy"] == policy
                     and r["container"] == c and int(r["inline_capacity"]) in {0, 8}), None)

    def pair(a, b, message, field="median"):
        if a and b and a[field] is not None and b[field] is not None:
            rating = " 任一样本组 CV 超过 10%，先复测。" if (
                a["unstable_cv_gt_10pct"] or b["unstable_cv_gt_10pct"]) else ""
            first = recheck.get(a["name"])
            second = recheck.get(b["name"])
            extra = (f' 复测中位数为 {first[field]:.3g} 和 {second[field]:.3g}。'
                     if first and second and first[field] is not None and second[field] is not None else "")
            unit = {"median": "ns/op", "ns_per_element": "ns/element", "ns_per_object": "ns/object"}[field]
            notes.append(f"- {message}，中位数为 **{a[field]:.3g} / {b[field]:.3g} {unit}**，"
                         f"比值 {a[field] / b[field]:.2f}。{rating}{extra}")

    pair(pick("append_all", "int", 4, "none", "vector"), pick("append_all", "int", 4, "none", "small"),
         "追加 4 个 int 的完整生命周期，Vector / 自制 SmallVector")
    pair(pick("append_all", "int", 9, "none", "small"), pick("append_all", "int", 8, "none", "small"),
         "自制 SmallVector 完整生命周期，追加 9 个 / 8 个 int")
    pair(pick("append_all", "int", 64, "none", "vector"), pick("append_all", "int", 64, "exact_request", "vector"),
         "Vector 追加 64 个 int，完整生命周期含自然增长 / 含一次 reserve")
    pair(pick("append_one", "blob64", 32, "full", "small"), pick("append_one", "blob64", 32, "full", "llvm"),
         "32 个 64 字节元素装满后的 Heap → Heap 单次追加，自制 / LLVM")
    pair(pick("copy_assign", "int", 64, "sufficient", "small"), pick("copy_assign", "int", 64, "sufficient", "llvm"),
         "已有足够容量的 64 元素拷贝赋值，自制 / LLVM")
    pair(pick("move_assign", "int", 4, "nonempty_target", "small"), pick("move_assign", "int", 4, "nonempty_target", "llvm"),
         "双方均为非空 Inline 的移动赋值，自制 / LLVM")
    pair(pick("index", "u64", 4096, "prepared", "small"), pick("data", "u64", 4096, "prepared", "small"),
         "自制 SmallVector 顺序下标 / 裸指针扫描", "ns_per_element")
    pair(pick("scan_uniform", "u64", 4, "fixed_4096_objects", "vector"),
         pick("scan_uniform", "u64", 4, "fixed_4096_objects", "small"),
         "扫描 4096 个各含 4 个 u64 的容器，Vector / 自制 SmallVector", "ns_per_object")

    unstable = sorted((r for r in rows if r["unstable_cv_gt_10pct"]), key=lambda r: -r["cv"])
    warning = (f"正式采样有 **{len(unstable)} / {len(rows)}** 组 CV > 10%。"
               f"另有 {sum(r['small_signal_lt_1ns'] for r in rows)} 组低于 1 ns/op，"
               "这些极短操作受测量底噪和编译器代码生成影响，汇总不计算其比值。")
    if unstable:
        warning += "\n\n最高波动的用例如下。\n\n"
        warning += "| 用例 | 正式 CV | 复测 CV |\n|---|---:|---:|\n"
        for row in unstable[:8]:
            other = recheck.get(row["name"])
            extra = f'{other["cv"]:.1%}' if other else "—"
            warning += f'| `{row["name"]}` | {row["cv"]:.1%} | {extra} |\n'
    near_floor = Counter(row["operation"] for row in rows if row["small_signal_lt_1ns"])
    if near_floor:
        warning += "\n\n接近底噪的用例包含 " + "、".join(f"`{op}` {count} 组" for op, count in near_floor.items()) + "。"
    return "\n".join(notes), warning


TIMING = [
    ("空构造+析构", "empty_lifetime", "int", 0, "none", "median"),
    ("自然追加", "append_all", "int", 4, "none", "median"),
    ("自然追加", "append_all", "int", 8, "none", "median"),
    ("自然追加", "append_all", "int", 9, "none", "median"),
    ("自然追加", "append_all", "int", 64, "none", "median"),
    ("先 reserve 后追加", "append_all", "int", 64, "exact_request", "median"),
    ("自然追加", "append_all", "int", 1024, "none", "median"),
    ("单次满容量追加¹", "append_one", "int", 8, "full", "median"),
    ("堆满后单次追加", "append_one", "int", 32, "full", "median"),
    ("堆满后单次追加", "append_one", "blob64", 32, "full", "median"),
    ("拷贝构造", "copy_construct", "int", 4, "normal", "median"),
    ("容量足够的拷贝赋值", "copy_assign", "int", 64, "sufficient", "median"),
    ("短字符串追加", "append_all", "string8", 9, "none", "median"),
    ("长字符串追加", "append_all", "string128", 9, "none", "median"),
    ("非空目标移动赋值¹", "move_assign", "int", 4, "nonempty_target", "median"),
    ("堆源到堆目标移动赋值", "move_assign", "int", 64, "heap_target", "median"),
]
READ = [
    ("顺序下标", "index", "u64", 4096, "prepared", "ns_per_element"),
    ("range-for", "range", "u64", 4096, "prepared", "ns_per_element"),
    ("裸指针", "data", "u64", 4096, "prepared", "ns_per_element"),
    ("随机索引", "random_index", "u64", 4096, "prepared", "ns_per_element"),
    ("大规模随机索引", "random_index", "u64", 262144, "prepared", "ns_per_element"),
]
CACHE = [
    ("4096 个空容器", "scan_uniform", "u64", 0, "fixed_4096_objects", "ns_per_object"),
    ("4096 个小容器", "scan_uniform", "u64", 4, "fixed_4096_objects", "ns_per_object"),
    ("4096 个混合容器", "scan_mixed", "u64", 0, "fixed_4096_objects", "ns_per_object"),
    ("约 1 MiB 对象数组", "scan_uniform", "u64", 4, "object_budget_1MiB", "ns_per_object"),
]


def summarize(output, repetitions):
    catalog_rows = csv_rows(output / "catalog.csv")
    catalog = {r["name"]: r for r in catalog_rows}
    if len(catalog) != len(catalog_rows):
        raise ValueError("Duplicate benchmark names")
    rows = case_rows(output / "raw/baseline.json", catalog, repetitions)
    compare(rows)
    save_csv(output / "benchmark_summary.csv", rows)
    recheck_path = output / "raw/recheck.json"
    recheck = {}
    if recheck_path.exists():
        records = case_rows(recheck_path, catalog, repetitions)
        compare(records)
        save_csv(output / "recheck_summary.csv", records)
        recheck = {r["name"]: r for r in records}

    index = ["# 原始 Google Benchmark 数据", ""]
    for name in ("smoke", "baseline", "recheck"):
        file = output / "raw" / f"{name}.json"
        if file.exists():
            samples = raw_samples(file)
            index.append(f"- `raw/{name}.json` 含 {len(samples)} 组，共 {sum(map(len, samples.values()))} 个原始样本。")
    (output / "raw_index.md").write_text("\n".join(index) + "\n")

    from report import write_reports
    write_reports(output, rows, recheck, repetitions)


def make_archive(output: Path):
    entries = {
        "CHAT_HANDOFF.md", "benchmark_report.md", "environment.txt", "methodology.md", "git_baseline.txt",
        "correctness.txt", "assembly_notes.md", "perf_results.txt", "raw_index.md", "benchmark_summary.csv",
        "recheck_summary.csv", "operation_counts.csv", "capacity_growth.csv", "object_layout.csv",
        "catalog.csv", "string_layout.csv", "benchmark_smoke_sanitized.txt", "source_manifest.sha256",
    }
    raw = [p for p in sorted((output / "raw").glob("*.json")) if p.is_file()]
    archive = output / "mycppcontainer-baseline-results.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as zip_out:
        for file in sorted(entries):
            path = output / file
            if path.is_file(): zip_out.write(path, file)
        for path in raw:
            zip_out.write(path, path.relative_to(output))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    archive.with_suffix(".zip.sha256").write_text(f"{digest}  {archive.name}\n")


def main():
    parser = argparse.ArgumentParser(description="Regenerate the container summaries and reports in a result directory.")
    parser.add_argument("data_dir", type=Path)
    parser.add_argument("--repetitions", type=int, default=5)
    parser.add_argument("--archive", action="store_true")
    args = parser.parse_args()
    summarize(args.data_dir, args.repetitions)
    if args.archive:
        make_archive(args.data_dir)


if __name__ == "__main__":
    main()
