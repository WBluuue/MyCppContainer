#!/usr/bin/env python3
"""Configure, verify, run and archive a MyCppContainer benchmark session."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import subprocess
import sys
from datetime import datetime, timezone

from summarize import make_archive, noisy_names, summarize

ROOT = Path(__file__).resolve().parents[3]
CORE_PATHS = ["include", "tests"]
SMOKE = r"^(B/append_all/.*/int/N[08]/n9/none|C/append_one/.*/int/N[08]/n32/|[DE]/.*/int/N[08]/n4/|I/scan_uniform/.*/u64/N[08]/n4/fixed)"
RECHECK = (r"^(B/append_all/.*/int/N[08]/n(8|9)/|C/append_one/.*/int/N[08]/n(8|32)/|"
           r"[DE]/(move_assign|copy_assign)/.*/int/N[08]/n4/(nonempty_target|sufficient)/|"
           r"F/(index|data)/.*/u64/N[08]/n4096/|I/scan_uniform/.*/u64/N[08]/n4/fixed)")


def command(args, log=None, check=True, env=None):
    args = [str(a) for a in args]
    result = subprocess.run(args, cwd=ROOT, env=env, text=True, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, check=False)
    if log:
        Path(log).write_text(f"$ {shlex.join(args)}\nexit={result.returncode}\n{result.stdout}")
    if check and result.returncode:
        raise RuntimeError(f"{shlex.join(args)} (exit {result.returncode}):\n{result.stdout[-4000:]}")
    return result


def read(path):
    try:
        return Path(path).read_text().strip()
    except OSError:
        return "unavailable"


def cpu_prefix(requested):
    allowed = sorted(os.sched_getaffinity(0))
    if requested is None:
        core_cpus = read("/sys/devices/cpu_core/cpus")
        def in_ranges(cpu):
            for match in re.finditer(r"(\d+)(?:-(\d+))?", core_cpus):
                lo, hi = match.groups()
                if int(lo) <= cpu <= int(hi or lo):
                    return True
            return False
        preferred = [cpu for cpu in allowed if cpu != 0 and in_ranges(cpu)]
        selected = preferred[0] if preferred else allowed[0]
    else:
        selected = requested
    if selected not in allowed:
        raise ValueError(f"CPU {selected} is not in the allowed set {allowed}")
    if shutil.which("taskset"):
        result = command(["taskset", "-c", selected, "true"], check=False)
        if not result.returncode:
            return ["taskset", "-c", str(selected)], selected
    return [], None


def correctness_evidence(args, output):
    if not args.validation_dir:
        (output / "correctness.txt").write_text("Correctness matrix was not supplied for this run.\n")
        return
    sections = []
    for cfg in ("debug", "release", "sanitized"):
        directory = args.validation_dir / cfg
        test = (directory / "ctest.log").read_text()
        result = re.search(r"100% tests passed(?:, 0 tests failed)? out of (\d+)", test)
        if not result or not int(result[1]):
            raise RuntimeError(f"No passing CTest result for {cfg}: {directory}")
        warnings = [line for line in (directory / "build.log").read_text().splitlines() if "warning:" in line]
        sections.append(f"{cfg}: {result[1]}/{result[1]} passed, {len(warnings)} compiler warnings\n"
                        + "\n".join(warnings) + "\n")
    (output / "correctness.txt").write_text("\n".join(sections))


def environment(args, exe, prefix, cpu):
    build = args.build_dir
    cache = read(build / "CMakeCache.txt")
    recorded = re.findall(r"^(?:CMAKE_(?:CXX_COMPILER|CXX_FLAGS(?:_RELEASE)?|BUILD_TYPE)"
                          r"|LLVM_DIR|benchmark_DIR|MYCPPCONTAINER_BENCHMARK_SANITIZERS"
                          r"|MYCPPCONTAINER_FETCH_BENCHMARK|MYCPPCONTAINER_BENCHMARK_ARCHIVE):.*$", cache, re.M)
    flags = json.loads((build / "compile_commands.json").read_text())
    own = next(item["command"] for item in flags if item["file"].endswith("/benchmarks/container/assembly_probe.cpp"))
    checked = [
        ["git", "rev-parse", "HEAD", "smallvector-baseline^{commit}"],
        ["git", "status", "--short", "--branch"],
        ["git", "diff", "--stat", "smallvector-baseline", "--", *CORE_PATHS],
        ["uname", "-srmo"], ["lscpu"], ["lscpu", "-C"], ["free", "-h"],
        ["cmake", "--version"], ["ninja", "--version"], [sys.executable, "--version"],
        ["llvm-config", "--version"], ["llvm-config", "--libs", "support"], ["perf", "--version"],
        [exe, "--versions"], ["ldd", exe],
    ]
    compiler = re.search(r"^CMAKE_CXX_COMPILER:FILEPATH=(.+)$", cache, re.M)
    if compiler:
        checked.append([compiler[1], "--version"])
    cpu_sys = Path(f"/sys/devices/system/cpu/cpu{cpu}")
    sections = [
        f"UTC session start: {datetime.now(timezone.utc).isoformat()}",
        f"Affinity command: {shlex.join(prefix) or 'unbound'}",
        f"Available CPUs: {sorted(os.sched_getaffinity(0))}",
        f"Core PMU CPUs: {read('/sys/devices/cpu_core/cpus')}",
        f"Atom PMU CPUs: {read('/sys/devices/cpu_atom/cpus')}",
        f"Governor: {read(cpu_sys / 'cpufreq/scaling_governor')}",
        f"Logical siblings: {read(cpu_sys / 'topology/thread_siblings_list')}",
        f"CPU max frequency (kHz): {read(cpu_sys / 'cpufreq/cpuinfo_max_freq')}",
        f"Kernel perf_event_paranoid: {read('/proc/sys/kernel/perf_event_paranoid')}",
        f"Load average before timing: {read('/proc/loadavg')}",
        f"OS: {read('/etc/os-release')}",
        f"Clock/timing flags: {args.min_time}s minimum CPU time, {args.warmup}s warmup, "
        f"{args.repetitions} repetitions, random interleaving requested",
        "CMake cache selections\n" + "\n".join(recorded),
        "Exact benchmark compilation example\n" + own,
    ]
    if compiler:
        macros = subprocess.run([compiler[1], "-dM", "-E", "-x", "c++", "-"], input="", text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False).stdout
        mode = re.search(r"^#define __cplusplus (.+)$", macros, re.M)
        if mode:
            sections.append(f"Compiler default __cplusplus: {mode[1]}")
    for query in checked:
        if shutil.which(str(query[0])):
            result = command(query, check=False)
            sections.append(f"$ {shlex.join(map(str, query))}\n{result.stdout.strip()}")
    return "\n\n".join(sections) + "\n"


def measure(exe, prefix, output, label, pattern, duration, warmup, repeats, interleave=True):
    target = output / "raw" / f"{label}.json"
    args = [*prefix, exe, f"--benchmark_filter={pattern}", f"--benchmark_min_time={duration}s",
            f"--benchmark_min_warmup_time={warmup}", f"--benchmark_repetitions={repeats}",
            f"--benchmark_out={target}", "--benchmark_out_format=json",
            "--benchmark_display_aggregates_only=true"]
    if interleave:
        args.append("--benchmark_enable_random_interleaving=true")
    command(args, output / f"{label}.log")
    if not target.stat().st_size:
        raise RuntimeError(f"Benchmark emitted no JSON. See {output / f'{label}.log'}")
    result = json.loads(target.read_text())
    iterations = [b for b in result["benchmarks"] if b.get("run_type", "iteration") == "iteration"]
    if not iterations or any(b.get("error_occurred") or b["iterations"] <= 0 for b in iterations):
        raise RuntimeError(f"Invalid or missing samples in {target}")
    return {b["run_name"] for b in iterations}


def perf_collect(exe, prefix, cpu, output, enabled, measured):
    path = output / "perf_results.txt"
    if not enabled or not shutil.which("perf"):
        path.write_text("perf skipped by request.\n" if not enabled else "perf command unavailable.\n")
        return
    pmu = "cpu"
    for kind in ("cpu_core", "cpu_atom"):
        members = read(f"/sys/devices/{kind}/cpus")
        if cpu is not None and any(int(a) <= cpu <= int(b or a)
                                   for a, b in re.findall(r"(\d+)(?:-(\d+))?", members)):
            pmu = kind
    sets = [
        ["cycles", "instructions", "branches", "branch-misses"],
        ["cache-references", "cache-misses", "L1-dcache-loads", "L1-dcache-load-misses"],
        ["LLC-loads", "LLC-load-misses"],
    ]
    cases = {
        "small_append": r"B/append_all/small/int/N8/n4/none//",
        "first_overflow": r"C/append_one/small/int/N8/n8/full/inline/",
        "heap_growth": r"C/append_one/small/int/N8/n32/full/heap/",
        "copy_assign": r"D/copy_assign/small/int/N8/n4/sufficient/inline/inline",
        "inline_move_assign": r"E/move_assign/small/int/N8/n4/nonempty_target/inline/inline",
        "small_objects_scan": r"I/scan_uniform/small/u64/N8/n4/fixed_4096_objects//",
    }
    with path.open("w") as log:
        log.write(f"PMU {pmu}, CPU {cpu}, perf_event_paranoid {read('/proc/sys/kernel/perf_event_paranoid')}\n"
                  "Process-wide user-space counters include the framework, calibration and untimed setup. "
                  "Do not normalize to cycles/op or instructions/op. Hardware groups are separate runs.\n")
        listing = command(["perf", "list", "hw", "cache"], check=False)
        log.write(f"\n$ perf list hw cache\n{listing.stdout}")
        for case, name in cases.items():
            if name not in measured:
                log.write(f"\n{case}: skipped by benchmark filter\n")
                continue
            for events in sets:
                event_string = ",".join(f"{pmu}/{event}/u" for event in events)
                # Put taskset outside perf so perf and its child inherit the same affinity.
                args = [*prefix, "perf", "stat", "-r", "3", "-e", event_string, "--", exe,
                        f"--benchmark_filter=^{name}$", "--benchmark_min_time=0.08s",
                        "--benchmark_min_warmup_time=0.02"]
                result = command(args, check=False)
                log.write(f"\n{case}\n$ {shlex.join(map(str, args))}\nexit={result.returncode}\n{result.stdout}")
                log.flush()
                if result.returncode and re.search(r"permission|not permitted|access to performance", result.stdout, re.I):
                    log.write("Further perf cases skipped following the permission failure.\n")
                    return


def disassembly(exe, output, build):
    target = output / "assembly_notes.md"
    if not shutil.which("objdump"):
        target.write_text("# 汇编观察\n\n环境缺少 objdump。\n")
        return
    flags = json.loads((build / "compile_commands.json").read_text())
    flags = next(item["command"] for item in flags if item["file"].endswith("/benchmarks/container/assembly_probe.cpp"))
    lines = ["# 汇编观察", "", "同一 Release 目标内的独立入口。以下摘录保留热路径、跳转及调用位置。",
             "", f"`{flags}`", ""]
    bodies = {}
    for name in ("sum_small_index", "sum_small_data", "sum_vector_index", "append_small", "append_vector", "append_llvm"):
        name = "lab_" + name
        result = command(["objdump", "-drwC", f"--disassemble={name}", exe], check=False)
        bodies[name] = result.stdout
        instructions = [line for line in result.stdout.splitlines() if re.match(r"\s+[0-9a-f]+:", line)]
        if len(instructions) > 36:
            head = instructions[:24]
            tail = [line for line in instructions[24:] if re.search(r"call|memcpy|memmove|movdqu|movups|paddq", line)]
            instructions = head + ["    …"] + tail
        lines += [f"## {name}", "", "```asm", *instructions, "```", ""]
    if shutil.which("nm"):
        result = command(["nm", "-DC", exe], check=False)
        symbols = [line for line in result.stdout.splitlines() if re.search(r"llvm::.*grow_pod|memmove|memcpy", line)]
        lines += ["## 动态符号", "", "```text", *symbols, "```", ""]
        linked = command(["ldd", exe], check=False)
        llvm = re.search(r"libLLVM\S*\s+=>\s+(\S+)", linked.stdout)
        if llvm:
            binary = llvm[1]
            exported = command(["nm", "-D", "--defined-only", binary], check=False)
            symbol = re.search(r"\b(_\w*SmallVectorBaseIjE8grow_pod\w*)(?:@|\s|$)", exported.stdout)
            if symbol:
                body = command(["objdump", "-d", f"--disassemble={symbol[1]}", binary], check=False)
                calls = [line for line in body.stdout.splitlines() if re.search(r"call.*(?:alloc|memcpy|memmove|free)", line)]
                lines += ["## LLVM grow_pod", "", f"`{binary}` · `{symbol[1]}`", "", "```asm", *calls, "```", ""]
    lines += ["## 代码生成观察", ""]
    index = bodies["lab_sum_small_index"]
    data = bodies["lab_sum_small_data"]
    if "paddq" in index and "paddq" in data:
        lines += ["- 下标和 data 求和的独立入口均出现 SIMD `paddq`，下标入口保留了进入循环前的地址比较。",
                  "  热循环没有独立的 `std::launder` 调用。"]
    for name in ("lab_append_small", "lab_append_vector"):
        body = bodies[name]
        if "movdqu" in body and "movups" in body and not re.search(r"call.*mem(?:cpy|move)", body):
            lines.append(f"- `{name}` 的 u64 增长包含内联 SIMD 搬迁循环，且该入口没有调用 `memcpy`/`memmove`。")
    if "growAndPushBack" in bodies["lab_append_llvm"]:
        lines.append("- LLVM 的 u64 追加用 32 位 size/capacity 运算并在满容量时进入 `growAndPushBack`。")
    lines += ["", "这些指令在选定入口出现。不同实例、元素类型与编译器可能生成其他路径。", ""]
    target.write_text("\n".join(lines))


def source_manifest(output):
    paths = [ROOT / "CMakeLists.txt", *sorted((ROOT / "include").rglob("*.hpp")),
             *sorted((ROOT / "tests").glob("*.cpp")), ROOT / "tests/CMakeLists.txt"]
    paths.append(ROOT / "benchmarks/CMakeLists.txt")
    suite = ROOT / "benchmarks/container"
    paths.extend([suite / "CMakeLists.txt", *sorted(suite.glob("*.cpp")),
                  *sorted((suite / "support").rglob("*.hpp"))])
    (output / "source_manifest.sha256").write_text("".join(
        f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.relative_to(ROOT)}\n" for path in paths
    ))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", type=Path, default=ROOT / "build/benchmarks-release")
    parser.add_argument("--result-dir", type=Path, default=ROOT / "benchmarks/container/results/baseline")
    parser.add_argument("--validation-dir", type=Path, help="Directory with current debug/release/sanitized CTest logs")
    parser.add_argument("--cpu", type=int)
    parser.add_argument("--repetitions", type=int, default=5)
    parser.add_argument("--filter", default=".")
    parser.add_argument("--min-time", type=float, default=0.012)
    parser.add_argument("--warmup", type=float, default=0.006)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--fetch-benchmark", action="store_true")
    parser.add_argument("--benchmark-archive", type=Path)
    parser.add_argument("--llvm-dir", type=Path)
    parser.add_argument("--benchmark-dir", type=Path)
    parser.add_argument("--no-perf", action="store_true")
    parser.add_argument("--no-recheck", action="store_true")
    args = parser.parse_args()
    if args.repetitions < 5 or args.min_time <= 0 or args.warmup < 0:
        parser.error("Formal runs require at least 5 repetitions, a positive sample time and nonnegative warmup")
    for tool in ("cmake", "ninja", "git"):
        if not shutil.which(tool): parser.error(f"{tool} is required")
    args.build_dir = args.build_dir.resolve()
    output = args.result_dir.resolve()
    exe = args.build_dir / "benchmarks/container/container_lab_benchmarks"
    prefix, cpu = cpu_prefix(args.cpu)
    output.mkdir(parents=True, exist_ok=False)
    (output / "raw").mkdir()
    try:
        (output / "commands.txt").write_text(shlex.join([sys.executable, *sys.argv]) + "\n")
        correctness_evidence(args, output)
        hashes = command(["git", "rev-parse", "HEAD", "smallvector-baseline^{commit}"], check=False)
        (output / "git_baseline.txt").write_text(hashes.stdout)
        unchanged = command(["git", "diff", "--quiet", "smallvector-baseline", "--", *CORE_PATHS],
                            check=False).returncode == 0
        with (output / "git_baseline.txt").open("a") as git_log:
            git_log.write(f"Core headers and tests match tag: {unchanged}\n")
        if not unchanged:
            print("Warning: core headers/tests differ from smallvector-baseline.", file=sys.stderr)
        cfg = ["cmake", "-S", ROOT, "-B", args.build_dir, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
               "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DBUILD_TESTING=OFF",
               "-DMYCPPCONTAINER_ENABLE_BENCHMARKS=ON", "-DMYCPPCONTAINER_BENCHMARK_SANITIZERS=OFF",
               f"-DMYCPPCONTAINER_FETCH_BENCHMARK={'ON' if args.fetch_benchmark or args.benchmark_archive else 'OFF'}"]
        if args.benchmark_archive: cfg.append(f"-DMYCPPCONTAINER_BENCHMARK_ARCHIVE={args.benchmark_archive.resolve()}")
        if args.llvm_dir: cfg.append(f"-DLLVM_DIR={args.llvm_dir.resolve()}")
        if args.benchmark_dir: cfg.append(f"-Dbenchmark_DIR={args.benchmark_dir.resolve()}")
        command(cfg, output / "configure.log")
        command(["cmake", "--build", args.build_dir, "--target", "container_lab_benchmarks",
                 "--parallel", args.jobs], output / "build.log")
        source_manifest(output)
        (output / "environment.txt").write_text(environment(args, exe, prefix, cpu))
        command([*prefix, exe, "--validate", output], output / "validate.log")
        smoke = measure(exe, prefix, output, "smoke", SMOKE, 0.001, 0, 1, False)
        if {name.split("/")[2] for name in smoke} != {"std", "vector", "small", "llvm"}:
            raise RuntimeError("Smoke did not exercise all four real container implementations")
        print(f"Smoke completed for {len(smoke)} cases. Running formal sampling.", flush=True)
        measured = measure(exe, prefix, output, "baseline", args.filter, args.min_time, args.warmup, args.repetitions)
        selected = {name for name in measured if re.search(RECHECK, name)}
        selected.update(noisy_names(output / "raw/baseline.json", selected))
        if not args.no_recheck and selected:
            pattern = "^(" + "|".join(map(re.escape, sorted(selected))) + ")$"
            print(f"Rechecking {len(selected)} representative cases.", flush=True)
            measure(exe, prefix, output, "recheck", pattern, max(args.min_time, 0.035), args.warmup, args.repetitions)
        perf_collect(exe, prefix, cpu, output, not args.no_perf, measured)
        disassembly(exe, output, args.build_dir)
        shutil.copyfile(ROOT / "docs/benchmarks/container/methodology.md", output / "methodology.md")
        summarize(output, args.repetitions)
        make_archive(output)
        print(f"{len(measured)} formal cases. Results: {output}")
    except (OSError, RuntimeError, ValueError, KeyError) as error:
        (output / "FAILED.txt").write_text(f"{error}\n")
        raise SystemExit(str(error)) from error


if __name__ == "__main__":
    main()
