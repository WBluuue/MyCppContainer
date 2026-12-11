#!/usr/bin/env python3
"""Independently check published timings, normalization and comparisons."""
import argparse
import csv
import json
from collections import defaultdict
from math import isclose, isfinite
from pathlib import Path
from statistics import fmean, median, stdev

NS = {"ns": 1, "us": 1e3, "ms": 1e6, "s": 1e9}
FAMILIES = ("std", "vector", "small", "llvm")


def unique_csv(path):
    rows = {}
    with path.open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            name = row["name"]
            if name in rows:
                raise ValueError(f"{path}: duplicate case {name}")
            rows[name] = row
    return rows


def same_number(actual, expected, detail):
    if expected is None:
        if actual == "":
            return
    elif actual and isclose(float(actual), expected, rel_tol=1e-12, abs_tol=1e-14):
        return
    raise ValueError(f"{detail}: got {actual!r}, expected {expected!r}")


def verify_run(raw_path, by_name, catalog, expected_repeats=None):
    groups = defaultdict(list)
    raw = json.loads(raw_path.read_text(encoding="utf-8"))["benchmarks"]
    for sample in raw:
        if sample["run_type"] == "iteration":
            groups[sample["run_name"]].append(sample)
    if not groups or set(groups) != set(by_name):
        raise ValueError(f"{raw_path}: raw and summary case lists differ")
    for name, samples in groups.items():
        row = by_name[name]
        original = catalog[name]
        parts = name.split("/")
        expected = [original[k] for k in ("experiment", "operation", "container", "element_type")]
        expected += ["N" + original["inline_capacity"], "n" + original["element_count"]]
        expected += [original[k] for k in ("reserve_policy", "source_mode", "target_mode")]
        if parts != expected or any(row[key] != value for key, value in original.items()):
            raise ValueError(f"{name}: inconsistent metadata or run name")
        batch = int(original["batch"])
        if batch <= 0 or row["unit"] != "ns/op":
            raise ValueError(f"{name}: invalid batch or units")
        repeats = int(row["repetitions"])
        if (expected_repeats and repeats != expected_repeats) or len(samples) != repeats:
            raise ValueError(f"{name}: inconsistent repetition count")
        if sorted(s["repetition_index"] for s in samples) != list(range(repeats)):
            raise ValueError(f"{name}: repeated or missing repetition index")
        def normalized(key):
            values = [s[key] * NS[s["time_unit"]] / batch for s in samples]
            if any(not isfinite(value) or value <= 0 for value in values):
                raise ValueError(f"{name}: invalid timing")
            return values

        if any(s.get("error_occurred") or s["iterations"] <= 0 or s["threads"] != 1 for s in samples):
            raise ValueError(f"{name}: invalid Google Benchmark sample")
        cpu = normalized("cpu_time")
        middle = median(cpu)
        fields = {"median": middle, "mean": fmean(cpu), "stddev": stdev(cpu),
                  "cv": stdev(cpu) / fmean(cpu), "wall_median_ns": median(normalized("real_time"))}
        for raw_key, derived_key in (("elements_per_op", "ns_per_element"), ("objects_per_op", "ns_per_object")):
            values = {s.get(raw_key) for s in samples}
            if len(values) != 1:
                raise ValueError(f"{name}: {raw_key} changes across repetitions")
            size = values.pop()
            fields[raw_key] = size
            fields[derived_key] = middle / size if size else None
        for key, value in fields.items():
            same_number(row[key], value, f"{name}: {key}")
        if row["small_signal_lt_1ns"] != str(middle < 1) or row["unstable_cv_gt_10pct"] != str(fields["cv"] > 0.1):
            raise ValueError(f"{name}: incorrect quality flags")
    return sum(map(len, groups.values()))


def verify_comparisons(rows):
    groups = defaultdict(dict)
    for row in rows:
        n = row["inline_capacity"]
        key = tuple(row[k] for k in ("experiment", "operation", "element_type", "element_count",
                                     "reserve_policy", "timing_scope"))
        key += ("8" if n == "0" else n, row["source_mode"] if row["experiment"] == "C" else "")
        family = row["container"]
        if family not in FAMILIES or family in groups[key]:
            raise ValueError(f"Duplicate or invalid comparison family for {row['name']}")
        groups[key][family] = row
    for group in groups.values():
        base = next(family for family in FAMILIES if family in group)
        budget = group[base]["reserve_policy"] == "object_budget_1MiB"
        column = "ns_per_object" if budget else "median"
        times = {k: float(row[column]) for k, row in group.items() if row["small_signal_lt_1ns"] == "False"}
        def ratio(a, b):
            return times[a] / times[b] if a in times and b in times else None

        for family, row in group.items():
            if row["baseline_container"] != base or row["comparison_unit"] != ("ns/object" if budget else "ns/op"):
                raise ValueError(f"{row['name']}: invalid comparison baseline or unit")
            for key, value in (("speedup", ratio(base, family)), ("std_over_vector", ratio("std", "vector")),
                               ("vector_over_small", ratio("vector", "small")),
                               ("llvm_over_small", ratio("llvm", "small"))):
                same_number(row[key], value, f"{row['name']}: {key}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("data_dir", type=Path)
    args = parser.parse_args()
    folder = args.data_dir
    try:
        catalog = unique_csv(folder / "catalog.csv")
        for label, csv_name in (("baseline", "benchmark_summary.csv"), ("recheck", "recheck_summary.csv")):
            summary = folder / csv_name
            if label == "recheck" and not summary.exists() and not (folder / "raw/recheck.json").exists():
                continue
            rows = unique_csv(summary)
            samples = verify_run(folder / f"raw/{label}.json", rows, catalog)
            verify_comparisons(rows.values())
            print(f"{label}: {len(rows)} verified cases, {samples} repetitions")
    except (OSError, KeyError, ValueError, TypeError, ZeroDivisionError) as error:
        parser.exit(1, f"Validation failed: {error}\n")


if __name__ == "__main__":
    main()
