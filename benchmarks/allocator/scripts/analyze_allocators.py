#!/usr/bin/env python3
"""Summarize allocator runs while retaining run-level and single-sample data."""
import argparse
from collections import defaultdict
import csv
import json
import math
from pathlib import Path
import statistics

from run_allocators import table


def load(path):
    with path.open(newline="") as file:
        return list(csv.DictReader(file))


def grouped(rows, key):
    buckets = defaultdict(list)
    for row in rows:
        buckets[key(row)].append(row)
    return buckets


def distribution(values):
    mean = statistics.mean(values)
    spread = statistics.stdev(values) if len(values) > 1 else 0
    return dict(mean_ns=mean, median_ns=statistics.median(values), stdev_ns=spread,
                cv_percent=100 * spread / mean if mean else 0,
                min_ns=min(values), max_ns=max(values))


def benchmark_summary(root):
    manifest = {row["id"]: row for row in load(root / "MANIFEST.csv")}
    completed = json.loads((root / "execution/completed_cases.json").read_text())
    scale = {"ns": 1, "us": 1e3, "ms": 1e6, "s": 1e9}
    rows = []
    for key, relative in sorted(completed.items()):
        phase, identifier = key.split("/")
        case_id, repetition = identifier.split("-")
        raw, = json.loads((root / relative).read_text())["benchmarks"]
        assert not raw.get("error_occurred") and raw["name"] == manifest[case_id]["case"]
        cpu = raw["cpu_time"] * scale[raw["time_unit"]]
        real = raw["real_time"] * scale[raw["time_unit"]]
        ops = raw["ops_per_batch"]
        rows.append(dict(**manifest[case_id], measurement=phase, repetition=int(repetition),
                         iterations=raw["iterations"], ops_per_batch=ops,
                         cpu_ns_per_batch=cpu, wall_ns_per_batch=real,
                         cpu_ns_per_op=cpu / ops, wall_ns_per_op=real / ops,
                         ops_per_second=1e9 * ops / cpu,
                         bytes_per_batch=raw.get("bytes_per_batch", ""), raw=relative))
    result = []
    for (phase, case_id), group in grouped(rows, lambda row: (row["measurement"], row["id"])).items():
        metrics = distribution([r["cpu_ns_per_op"] for r in group])
        result.append(dict(**manifest[case_id], measurement=phase, runs=len(group),
                           **metrics, median_batch_ns=statistics.median(r["cpu_ns_per_batch"] for r in group),
                           median_wall_ns=statistics.median(r["wall_ns_per_op"] for r in group),
                           ops_per_second=1e9 / metrics["median_ns"]))
    dest = root / "processed"
    table(dest / "all_cases.csv", rows)
    table(dest / "summary.csv", result)
    for group, filename in (("F", "fixed_block_pool"), ("O", "object_pool"), ("C", "chunk_management"),
                            ("A", "arena_allocator"), ("D", "arena_variants"), ("P", "pretouch")):
        table(dest / f"{filename}.csv", [r for r in result if r["family"] == group])
    return result


def aggregate_diagnostics(root):
    dest = root / "processed"
    ar = root / "raw/memory_statistics"
    arena = [r for p in sorted(ar.glob("arena_*.csv")) for r in load(p)]
    pools = [r for p in sorted(ar.glob("pool_*.csv")) for r in load(p)]
    layouts = load(ar / "chunk_layout.csv") if (ar / "chunk_layout.csv").exists() else []
    growth = [r for p in sorted(ar.glob("growth_*.csv")) for r in load(p)]
    metadata = [r for p in sorted(ar.glob("meta_phases_*.csv")) for r in load(p)]
    meta_summary = []
    for (layout, chunks), group in grouped(metadata, lambda r: (r["layout"], r["chunks"])).items():
        for phase in ("create", "destroy"):
            values = [int(r[f"{phase}_ns_batch"]) / int(r["sequences"]) for r in group]
            meta_summary.append(dict(layout=layout, chunks=chunks, phase=phase, batches=len(group),
                                     **distribution(values)))
    table(dest / "metadata_phases.csv", meta_summary)
    for rows, name, live, held in (
        (arena, "arena_memory", "current_live_payload_bytes", "current_allocated_bytes"),
        (pools, "pool_memory", "current_live_payload_bytes", "current_allocated_bytes"),
        (layouts, "chunk_layout", "live_payload", "held_bytes"),
        (growth, "growth_memory", "live_bytes", "held_bytes"),
    ):
        for row in rows:
            row["utilization_pct"] = 100 * int(row[live]) / int(row[held])
        table(dest / f"{name}.csv", rows)
    memory = []
    for family, rows, live, held in (("arena", arena, "current_live_payload_bytes", "current_allocated_bytes"),
                                    ("pool", pools, "current_live_payload_bytes", "current_allocated_bytes"),
                                    ("chunks", layouts, "live_payload", "held_bytes"),
                                    ("growth", growth, "live_bytes", "held_bytes")):
        for row in rows:
            memory.append(dict(family=family, live_bytes=row[live], held_bytes=row[held],
                               utilization_pct=row["utilization_pct"],
                               raw_group=json.dumps(row, separators=(",", ":"))))
    table(dest / "memory_utilization.csv", memory)
    phase_rows = [dict(repetition=p.stem.split("_")[-1], raw=p.name, **r)
                  for p in sorted((root / "raw/pretouch").glob("*.csv")) for r in load(p)]
    table(dest / "pretouch_phase_runs.csv", phase_rows)
    keys = ("backend", "reserve", "touch", "capacity", "count", "block", "chunk", "phase")
    means = []
    for key, group in grouped(phase_rows, lambda r: tuple(r[k] for k in keys)).items():
        medians = {key: statistics.median(int(r[key]) for r in group)
                   for key in ("ns", "touch_ns", "minor", "major", "total_faults", "rss_bytes",
                               "peak_rss_bytes", "allocation_count", "deallocation_count",
                               "total_allocated_bytes", "current_allocated_bytes",
                               "peak_allocated_bytes", "current_live_payload_bytes", "touched_pages")}
        means.append(dict(zip(keys, key), runs=len(group), **medians,
                          stdev_ns=statistics.stdev(int(r["ns"]) for r in group) if len(group) > 1 else 0))
    table(dest / "pretouch_phases.csv", means)
    lifetime = []
    measured = ("reserve", "allocate", "first_write", "release")
    for key, group in grouped(phase_rows, lambda r: tuple(r[k] for k in (*keys[:-1], "repetition"))).items():
        phases = {r["phase"]: r for r in group}
        if not set(measured) <= phases.keys():
            continue
        lifetime.append(dict(zip((*keys[:-1], "repetition"), key),
                             ns=sum(int(phases[p]["ns"]) for p in measured),
                             minor=sum(int(phases[p]["minor"]) for p in measured),
                             setup_ns=int(phases["reserve"]["ns"]),
                             first_access_ns=int(phases["allocate"]["ns"]) + int(phases["first_write"]["ns"]),
                             setup_touch_ns=int(phases["reserve"]["touch_ns"])))
    table(dest / "pretouch_diagnostic_lifetime.csv", lifetime)
    tail = []
    for path in sorted((root / "raw/tail_latency").glob("*.csv")):
        values = sorted(int(row["ns"]) for row in load(path))
        if not values:
            continue
        rank = lambda quantile: values[max(0, math.ceil(quantile * len(values)) - 1)]
        tail.append(dict(path=path.stem, samples=len(values), p50_ns=rank(.5), p95_ns=rank(.95),
                         p99_ns=rank(.99), p999_ns=rank(.999), max_ns=values[-1], raw=path.name))
    table(dest / "tail_latency.csv", tail)
    perf = []
    for file in sorted((root / "raw/perf").glob("*.csv")):
        case, run = file.stem.rsplit("_", 1)
        for line in file.read_text().splitlines():
            if not line or line.startswith("#"):
                continue
            columns = line.split(";")
            if len(columns) < 5:
                continue
            value, unit, event, elapsed, running_pct = columns[:5]
            try:
                value = float(value)
            except ValueError:
                continue
            perf.append(dict(case=case, repetition=run, event=event, value=value,
                             unit=unit, running_ns=elapsed, running_pct=running_pct, raw=file.name))
    table(dest / "perf_process.csv", perf)
    execution = root / "execution"
    f = execution / "failures.jsonl"
    failures = [json.loads(line) for line in f.read_text().splitlines()] if f.exists() else []
    table(execution / "failed_cases.csv", failures, ["time", "kind", "name", "status", "detail"])
    perf_failures = [r for r in failures if r["kind"] == "perf" and r["name"] == "all"]
    table(execution / "skipped_cases.csv", perf_failures, ["time", "kind", "name", "status", "detail"])


def figures(root, summary):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    out = root / "figures"
    out.mkdir(exist_ok=True)
    formal = [r for r in summary if r["measurement"] == "formal"]
    matplotlib.rcParams.update({"font.size": 10, "axes.grid": True, "axes.axisbelow": True,
                                 "svg.hashsalt": "allocator-baseline"})
    colors = ("#3976a3", "#b96541", "#569071", "#8c6ca2", "#c99749", "#597385")

    def save(fig, name):
        fig.tight_layout()
        fig.savefig(out / f"{name}.png", dpi=160)
        fig.savefig(out / f"{name}.svg")
        plt.close(fig)

    def chart(name, title, selection, label=lambda r: r["variant"], axis="CPU ns/op (lower is better)", log=False):
        if not selection:
            return
        fig, ax = plt.subplots(figsize=(9, max(2.7, 1.65 + len(selection) * .25)))
        graph = list(reversed(selection))
        medians = [r["median_ns"] for r in graph]
        lows = [r["median_ns"] - r["min_ns"] for r in graph]
        highs = [r["max_ns"] - r["median_ns"] for r in graph]
        ax.barh(range(len(graph)), medians, color=[colors[i % len(colors)] for i in range(len(graph))])
        ax.errorbar(medians, range(len(graph)), xerr=[lows, highs], fmt="none", color="#353535", capsize=2)
        ax.set_yticks(range(len(graph)), [label(r) for r in graph])
        if log:
            ax.set_xscale("log")
        ax.set_title(title)
        ax.set_xlabel(axis)
        save(fig, name)

    def get(family, mode, suffix=None, variants=None):
        return [r for r in formal if r["family"] == family and r["mode"] == mode and
                (variants is None or r["variant"] in variants) and
                (suffix is None or r["parameters"] in suffix)]

    chart("fixed-reuse", "Fixed-size immediate reuse · 64 B, alignment 16",
          get("F", "immediate", {"64/16/256/256/lifo"}))
    chart("fixed-size", "Immediate reuse across Block sizes",
          get("F", "immediate", variants={"new", "pmr_pool", "grow"}),
          lambda r: f"{r['variant']} · {r['parameters'].split('/')[0]} B")
    chart("fixed-order", "Return order · 4096 Blocks, 64 B",
          get("F", "batch", {"64/16/256/4096/lifo", "64/16/256/4096/fifo", "64/16/256/4096/random"},
              {"new", "pmr_pool", "grow"}), lambda r: r["variant"] + " · " + r["parameters"].split("/")[-1])
    reserve = [r for r in formal if r["family"] == "F" and r["mode"] in {"fresh", "reserved"} and
               r["variant"] == "grow"]
    chart("fixed-reserve", "Allocation-only · reserve and Chunk-size sweep", reserve,
          lambda r: r["mode"] + " · " + r["parameters"].split("/")[2] + " Blocks/Chunk", log=True)
    chart("object", "Object lifetime · manual and ObjectPool",
          [r for r in formal if r["family"] == "O" and r["variant"] in {"manual", "object"}],
          lambda r: f"{r['variant']} · {r['mode']} · {r['parameters'].split('/')[0]}")
    chart("chunk-boundary", "Metadata append · fourth to fifth Chunk",
          get("C", "meta_append", {"4", "5", "8", "16"}),
          lambda r: f"{r['variant']} · {r['parameters']}", axis="CPU ns per append (lower is better)", log=True)
    chart("chunk-traversal", "Metadata traversal",
          get("C", "meta_traverse", {"64", "1024"}),
          lambda r: f"{r['variant']} · {r['parameters']}", axis="CPU ns per descriptor (lower is better)")
    chart("chunk-end-to-end", "End-to-end Chunk pool · 64 Chunks or pools",
          [r for r in formal if r["family"] == "C" and r["parameters"] == "64" and
           r["mode"] in {"fresh", "warm", "density"}], lambda r: r["mode"] + " · " + r["variant"])
    chart("arena-batches", "Arena allocation-only · fixed and mixed alignment",
          get("A", "allocate", {"fixed/4096/4096/64", "mixed_align/4096/4096/64"}),
          lambda r: f"{r['variant']} · {r['parameters'].split('/')[0]}", log=True)
    chart("arena-reclaim", "Arena reset and release · workset relative to first Slab",
          [r for r in formal if r["family"] == "A" and r["mode"].startswith("reclaim")],
          lambda r: r["mode"] + " · " + r["variant"] + " · " + "/".join(r["parameters"].split("/")[:2]),
          axis="CPU ns per reclamation (lower is better)", log=True)
    for kind in ("alignment", "order", "growth"):
        chart(f"arena-{kind}", f"Arena design control · {kind}",
              get("D", kind), lambda r: r["variant"] + " · " + r["parameters"])
    chart("pretouch-phases", "Pre-touch · allocation and first write",
          [r for r in formal if r["family"] == "P" and
           r["mode"] in {"allocate", "first_write", "first_write_full", "warm", "churn"} and
           r["parameters"].endswith("growable")],
          lambda r: r["mode"] + " · " + r["variant"], log=True)
    chart("pretouch-growth", "Pre-touch · first, refill and preparation",
          [r for r in formal if r["family"] == "P" and r["mode"] in {"first", "growth", "reserve_setup"}],
          lambda r: r["mode"] + " · " + r["variant"],
          axis="CPU ns per measured phase (lower is better)", log=True)
    chart("pretouch-lifetime", "Pre-touch · complete lifecycle and partial utilization",
          get("P", "full"), lambda r: r["variant"] + " · " + r["parameters"].split("/")[2] + " Blocks",
          axis="CPU ns per lifecycle (lower is better)", log=True)

    def med_bar(name, title, rows, label, columns, axis, log=False):
        if not rows:
            return
        fig, ax = plt.subplots(figsize=(10, max(3.6, 1.8 + len(rows)*.32)))
        width = .72 / len(columns)
        for i, (key, legend) in enumerate(columns):
            ax.barh([j + i*width for j in range(len(rows))],
                    [float(r[key]) for r in rows], height=width, label=legend)
        ax.set_yticks([j + (len(columns)-1)*width/2 for j in range(len(rows))], [label(r) for r in rows])
        ax.set_xlabel(axis)
        ax.set_title(title)
        if log:
            ax.set_xscale("symlog", linthresh=1)
        ax.legend()
        save(fig, name)

    processed = root / "processed"
    if (processed / "pretouch_phases.csv").exists():
        phase_rows = load(processed / "pretouch_phases.csv")
        selected = [r for r in phase_rows if r["phase"] in {"reserve", "allocate", "first_write"} and
                    r["capacity"] == "65536"]
        label = lambda r: f"{r['backend']} · reserve {r['reserve']} · touch {r['touch']} · {r['phase']}"
        med_bar("pretouch-faults", "Page diagnostics · 4 MiB · five independent processes",
                selected, label, [("minor", "Minor faults"), ("major", "Major faults")], "Faults per phase")
        med_bar("pretouch-rss", "RSS sampled after first write · 64 MiB reserved",
                [dict(r, mib=int(r["rss_bytes"].split(".")[0]) / (1024**2)) for r in phase_rows
                 if r["phase"] == "first_write" and r["capacity"] == "262144" and r["reserve"] == "1"],
                lambda r: f"{r['backend']} · {r['count']} used · touch {r['touch']}",
                [("mib", "RSS")], "Process RSS (MiB)")
    if (processed / "arena_memory.csv").exists():
        med_bar("memory-arena", "Arena live payload and held upstream storage",
                [r for r in load(processed / "arena_memory.csv")
                 if r["initial"] == "4096" and r["requests"] in {"256", "4096"}],
                lambda r: r["mix"] + " · " + r["requests"],
                [("current_live_payload_bytes", "Live payload"), ("current_allocated_bytes", "Held storage")],
                "Bytes", log=True)
    if (processed / "chunk_layout.csv").exists():
        med_bar("chunk-density-layout", "Pool object footprint and modeled descriptor heap",
                [r for r in load(processed / "chunk_layout.csv") if r["chunks"] in {"1", "4", "5", "64"}],
                lambda r: f"{r['layout']} · {r['chunks']} Chunks",
                [("pool_size", "Pool object"), ("modeled_descriptor_heap", "Descriptor heap")], "Bytes")
    if (processed / "metadata_phases.csv").exists():
        med_bar("metadata-lifetimes", "Metadata-only whole sequence construction and destruction",
                [r for r in load(processed / "metadata_phases.csv") if r["chunks"] in {"4", "5", "64", "1024"}],
                lambda r: f"{r['layout']} · {r['chunks']} · {r['phase']}",
                [("median_ns", "Median of 32-sequence batches")], "Wall ns per sequence", log=True)
    if (processed / "growth_memory.csv").exists():
        med_bar("growth-memory", "Fixed vs geometric growth · 8192 ordinary requests",
                load(processed / "growth_memory.csv"), lambda r: r["policy"] + " · " + r["initial"],
                [("allocations", "Upstream allocations")], "Calls")
    if (processed / "tail_latency.csv").exists():
        med_bar("tail-latency", "Single-operation latency, unadjusted clock cost",
                load(processed / "tail_latency.csv"), lambda r: r["path"],
                [("p50_ns", "p50"), ("p95_ns", "p95"), ("p99_ns", "p99"), ("p999_ns", "p99.9")],
                "Measured ns (lower is better)", log=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path)
    parser.add_argument("--plots", action="store_true")
    args = parser.parse_args()
    (args.results / "processed").mkdir(exist_ok=True)
    summary = benchmark_summary(args.results)
    aggregate_diagnostics(args.results)
    if args.plots:
        figures(args.results, summary)


if __name__ == "__main__":
    main()
