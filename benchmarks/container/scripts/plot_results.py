#!/usr/bin/env python3
"""Generate the nine baseline SVG figures from verified CSV files."""
import argparse
from dataclasses import dataclass
import csv
from math import isfinite
from pathlib import Path

try:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.lines import Line2D
except ImportError as error:
    raise SystemExit("Matplotlib is required. Install it in a local environment (see docs/benchmarks).") from error

ROOT = Path(__file__).resolve().parents[3]
FAMILIES = ("std", "vector", "small", "llvm")
SBO = FAMILIES[2:]
N_VALUES = (1, 2, 4, 8, 16, 32, 64)
LABEL = {"std": "std::vector", "vector": "MyCppContainer Vector",
         "small": "MyCppContainer SmallVector", "llvm": "LLVM SmallVector"}
COLOR = dict(zip(FAMILIES, ("#52647b", "#b14b26", "#007579", "#694bb0")))
MARKER = dict(zip(FAMILIES, ("o", "s", "^", "P")))
UNIT_FIELDS = {"ns/op": ("median", None), "ns/element": ("ns_per_element", "elements_per_op"),
               "ns/object": ("ns_per_object", "objects_per_op")}


@dataclass(frozen=True)
class Point:
    value: float
    sd: float = 0
    high_cv: bool = False


def records(path, key_fields):
    result = {}
    with path.open(newline="", encoding="utf-8") as stream:
        for row in csv.DictReader(stream):
            key = tuple(row[k] for k in key_fields)
            if key in result:
                raise ValueError(f"{path}: duplicate row {key}")
            result[key] = row
    if not result:
        raise ValueError(f"{path}: empty dataset")
    return result


class Data:
    def __init__(self, directory):
        self.timing = tuple(records(directory / "benchmark_summary.csv", ("name",)).values())
        self.sizes = records(directory / "object_layout.csv", ("container", "element_type", "inline_capacity"))

    def time(self, family, operation, n, policy, element="int", inline=None, unit="ns/op", **extra):
        inline = (8 if family in SBO else 0) if inline is None else inline
        expected = dict(container=family, operation=operation, element_count=str(n),
                        reserve_policy=policy, element_type=element, inline_capacity=str(inline), **extra)
        matched = [r for r in self.timing if all(r[k] == v for k, v in expected.items())]
        if len(matched) != 1:
            raise ValueError(f"Expected exactly one timing for {expected}, found {len(matched)}")
        row = matched[0]
        if row["unit"] != "ns/op" or unit not in UNIT_FIELDS:
            raise ValueError(f"{row['name']}: invalid timing unit")
        value, divisor = UNIT_FIELDS[unit]
        center = float(row[value])
        sd = float(row["stddev"]) / (float(row[divisor]) if divisor else 1)
        cv = float(row["cv"])
        if not all(isfinite(v) and v >= 0 for v in (center, sd, cv)):
            raise ValueError(f"{row['name']}: invalid timing or dispersion")
        return Point(center, sd, cv > 0.10)

    def size(self, family, element, inline):
        key = (family, element, str(inline))
        if key not in self.sizes:
            raise ValueError(f"No object layout row for {key}")
        size = int(self.sizes[key]["container_size"])
        if size <= 0:
            raise ValueError(f"Invalid container size for {key}")
        return Point(size)


def style():
    plt.rcParams.update({
        "font.family": "DejaVu Sans", "font.size": 10, "text.color": "#172737",
        "axes.labelcolor": "#243447", "axes.edgecolor": "#a8b7c5", "axes.axisbelow": True,
        "axes.spines.top": False, "axes.spines.right": False, "axes.titlesize": 11,
        "xtick.color": "#384a5d", "ytick.color": "#384a5d", "grid.color": "#dce5ed",
        "grid.linewidth": 0.6, "svg.hashsalt": "mycppcontainer-baseline", "svg.fonttype": "none",
        "figure.facecolor": "white",
    })


def panels(title, cols=1, rows=1, size=(9.3, 4.6), sharey=False):
    fig, axes = plt.subplots(rows, cols, figsize=size, squeeze=False, sharey=sharey)
    fig.suptitle(title, x=0.072, y=0.965, ha="left", fontsize=16, weight="bold")
    fig.subplots_adjust(left=0.105, right=0.965, top=0.82 if rows == 1 else 0.86,
                        bottom=0.29 if rows == 1 else 0.245, wspace=0.28, hspace=0.48)
    return fig, list(axes.flat)


def draw(ax, categories, families, lookup, *, unit="CPU time (ns/op)", x="", line=False):
    positions = list(range(len(categories)))
    width = 0.76 / len(families)
    for j, family in enumerate(families):
        points = [lookup(family, i) for i in positions]
        ys = [p.value for p in points]
        xs = positions if line else [p + width * (j - (len(families) - 1) / 2) for p in positions]
        spread = {"yerr": [p.sd for p in points], "capsize": 2, "elinewidth": 0.9, "ecolor": COLOR[family]}
        if line:
            ax.errorbar(xs, ys, color=COLOR[family], marker=MARKER[family], markersize=4,
                        linewidth=1.55, **spread)
        else:
            ax.bar(xs, ys, width=width * 0.86, color=COLOR[family], yerr=spread["yerr"],
                   error_kw={k: v for k, v in spread.items() if k != "yerr"})
        for xx, point in zip(xs, points):
            if point.high_cv:
                ax.scatter(xx, point.value + point.sd, s=26, marker="D", facecolor="white",
                           edgecolor=COLOR[family], linewidth=1, zorder=6)
    ax.set_xticks(positions, categories)
    ax.set_ylabel(unit)
    if x:
        ax.set_xlabel(x)
    ax.grid(axis="y")


def save(fig, folder, file, families, caption, timed=True):
    for ax in fig.axes:
        siblings = ax.get_shared_y_axes().get_siblings(ax)
        maximum = max(panel.dataLim.ymax for panel in siblings)
        ax.set_ylim(0, maximum * 1.12)
    handles = [Line2D([], [], color=COLOR[f], marker=MARKER[f], linewidth=1.8, label=LABEL[f]) for f in families]
    fig.legend(handles=handles, loc="lower center", bbox_to_anchor=(0.5, 0.107),
               ncols=len(families), frameon=False, fontsize=9)
    footer = "CPU median ± 1 sample SD. Open diamond marks CV > 10%." if timed else ""
    fig.text(0.105, 0.058, caption, fontsize=9, color="#33495e", va="center")
    if footer:
        fig.text(0.105, 0.024, footer, fontsize=8, color="#44576b", va="center")
    path = folder / file
    fig.savefig(path, metadata={"Date": None, "Title": fig.get_suptitle()})
    # Matplotlib leaves spaces at the ends of multi-line SVG path commands.
    svg = path.read_text(encoding="utf-8")
    path.write_text("\n".join(line.rstrip() for line in svg.splitlines()) + "\n", encoding="utf-8")
    plt.close(fig)


def make_figures(data, folder):
    def draw_timing(ax, categories, lookup, *, families=FAMILIES, unit="ns/op", **kwargs):
        draw(ax, categories, families, lookup, unit=f"CPU time ({unit})", **kwargs)

    n = (1, 2, 4, 7, 8, 9, 16)
    fig, (ax,) = panels("Natural append of small int sequences")
    ax.axvspan(4.5, 6.25, facecolor="#edf3f7", zorder=0)
    ax.axvline(4.5, color="#8195a9", linestyle="--", linewidth=1)
    ax.text(4.62, 0.96, "Exceeds N=8", transform=ax.get_xaxis_transform(), color="#44576b",
            fontsize=9, va="top")
    draw_timing(ax, n, lambda f, i: data.time(f, "append_all", n[i], "none"), x="Elements appended", line=True)
    save(fig, folder, "a-small-append.svg", FAMILIES, "Full lifetime: construct, append (including growth), and destroy. SBO capacity N=8.")

    n = (8, 9, 32, 64, 256)
    fig, axes = panels("Effect of reserve on int append", cols=2, size=(10.4, 4.6), sharey=True)
    for ax, policy, title in zip(axes, ("none", "exact_request"), ("Natural growth", "One reserve before append")):
        ax.set_title(title, loc="left")
        draw_timing(ax, n, lambda f, i: data.time(f, "append_all", n[i], policy),
                    x="Elements appended", line=True)
    save(fig, folder, "b-reserve.svg", FAMILIES, "Full lifetime, including reserve where selected. SBO capacity N=8. Both panels use the same scale.")

    fig, (ax,) = panels("First overflow from inline to heap storage")
    draw_timing(ax, N_VALUES, lambda f, i: data.time(f, "append_one", N_VALUES[i], "full",
                inline=N_VALUES[i], source_mode="inline"), x="Inline capacity N (initial size = N)", families=SBO, line=True)
    save(fig, folder, "c-inline-overflow.svg", SBO, "One int append after a full inline setup. Setup and final teardown are outside the timed region.")

    fig, axes = panels("Repeated copy assignment", cols=3, size=(12.2, 4.65))
    for ax, element, title in zip(axes, ("int", "blob64", "string128"), ("int", "64-byte trivial value", "128-character string")):
        ax.set_title(title, loc="left")
        draw_timing(ax, (4, 64), lambda f, i: data.time(f, "copy_assign_repeat",
                    (4, 64)[i], "primed_target", element), x="Source elements")
    save(fig, folder, "d-copy-assignment.svg", FAMILIES, "Steady state: assign into a warmed target. SBO capacity N=8. Panel scales differ by element type.")

    fig, (left, right) = panels("Move construction and move assignment", cols=2, size=(11.4, 4.8))
    left.set_title("Move construction", loc="left")
    draw_timing(left, ("Inline\n4 ints", "Heap\n64 ints"), lambda f, i: data.time(f, "move_construct",
                (4, 64)[i], "normal", source_mode=("inline", "heap")[i]), families=SBO)
    right.set_title("Move assignment", loc="left")
    modes = ((4, "empty_target", "inline", "inline"), (4, "nonempty_target", "inline", "inline"),
             (4, "heap_target", "inline", "heap"), (64, "heap_target", "heap", "heap"))
    def assignment(f, i):
        count, policy, source, target = modes[i]
        return data.time(f, "move_assign", count, policy, source_mode=source, target_mode=target)
    draw_timing(right, ("Inline →\nempty inline", "Inline →\nlive inline", "Inline →\nheap", "Heap →\nheap"),
                assignment, families=SBO)
    save(fig, folder, "e-moves.svg", SBO, "N=8. Source/target setup and final teardown excluded. Assignment includes cleanup.")

    fig, (ax,) = panels("Access throughput over 4,096 uint64_t values")
    methods = ("index", "range", "data", "random_index")
    draw_timing(ax, ("operator[]", "Range-for", "data()", "Shuffled indices"), lambda f, i:
                data.time(f, methods[i], 4096, "prepared", "u64", unit="ns/element"), unit="ns/element")
    save(fig, folder, "f-access.svg", FAMILIES, "Traverse and sum prefilled storage. Index preparation is excluded. SBO capacity N=8.")

    fig, (left, right) = panels("Container object size", cols=2, size=(10.3, 4.65))
    left.set_title("Four container families", loc="left")
    draw(left, ("int", "uint64_t"), FAMILIES,
         lambda f, i: data.size(f, ("int", "u64")[i], 8 if f in SBO else 0), unit="sizeof (bytes)")
    right.set_title("SBO sweep for uint64_t", loc="left")
    draw(right, N_VALUES, SBO, lambda f, i: data.size(f, "u64", N_VALUES[i]),
         unit="sizeof (bytes)", x="Inline capacity N", line=True)
    save(fig, folder, "g-object-size.svg", FAMILIES, "Left panel uses N=8 for SBO. sizeof covers the object and inline bytes. External heap storage is excluded.", timed=False)

    fig, axes = panels("Scanning many small containers", cols=3, size=(12.2, 4.65))
    for ax, policy, title in zip(axes[:2], ("fixed_4096_objects", "object_budget_1MiB"),
                                ("Fixed 4,096 objects", "Fixed ~1 MiB object array")):
        ax.set_title(title, loc="left")
        draw_timing(ax, ("Empty", "1", "4", "Mixed"), lambda f, i: data.time(f,
                    "scan_mixed" if i == 3 else "scan_uniform", (0, 1, 4, 0)[i],
                    policy, "u64", unit="ns/object"), unit="ns/object", x="Elements per object")
    axes[2].set_title("SBO sweep, 4 elements each", loc="left")
    draw_timing(axes[2], N_VALUES, lambda f, i: data.time(f, "scan_uniform", 4,
                "fixed_4096_objects", "u64", inline=N_VALUES[i], unit="ns/object"),
                unit="ns/object", x="Inline capacity N", families=SBO, line=True)
    save(fig, folder, "h-density.svg", FAMILIES, "Steady-state size + traversal + sum. N=8 in the first two panels. Budget excludes external heap storage.")

    fig, axes = panels("Append of short and long strings", cols=2, rows=2, size=(10.6, 7.25), sharey="row")
    n = (4, 8, 9, 64)
    for i, ax in enumerate(axes):
        element, length = (("string8", 8), ("string128", 128))[i // 2]
        policy, title = (("none", "natural growth"), ("exact_request", "one reserve"))[i % 2]
        ax.set_title(f"{length}-character strings, {title}", loc="left")
        draw_timing(ax, n, lambda f, i: data.time(f, "append_all", n[i], policy, element),
                    x="Strings appended" if length == 128 else "", line=True)
    save(fig, folder, "i-string-append.svg", FAMILIES, "Full lifetime, including string storage work and reserve where selected. SBO capacity N=8.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input-dir", type=Path, default=ROOT / "docs/benchmarks/container/data")
    parser.add_argument("--output-dir", type=Path, default=ROOT / "benchmarks/container/results/figures")
    args = parser.parse_args()
    try:
        data = Data(args.input_dir)
        args.output_dir.mkdir(parents=True, exist_ok=True)
        style()
        make_figures(data, args.output_dir)
    except (OSError, KeyError, ValueError, ZeroDivisionError) as error:
        parser.exit(1, f"Figure generation failed: {error}\n")
    print(f"Generated nine SVG figures in {args.output_dir}")


if __name__ == "__main__":
    main()
