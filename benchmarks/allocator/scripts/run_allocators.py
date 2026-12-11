#!/usr/bin/env python3
"""Run and resume the allocator study with per-process raw samples."""
import argparse
import csv
import fcntl
import hashlib
import json
import os
import random
import re
import shlex
import subprocess
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SEED = 0x42A110C


def now():
    return datetime.now(timezone.utc).isoformat(timespec="seconds")


def json_save(path, data):
    temporary = path.with_suffix(".tmp")
    temporary.write_text(json.dumps(data, indent=2) + "\n")
    temporary.replace(path)


def table(path, rows, fields=None):
    rows = list(rows)
    if not rows and fields is None:
        return
    with path.open("w", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields or list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def clean_inherit():
    return {key: value for key, value in os.environ.items()
            if key not in {"ASAN_OPTIONS", "UBSAN_OPTIONS", "LSAN_OPTIONS"}}


def read(path):
    try:
        return path.read_text().strip()
    except OSError:
        return "unavailable"


def int_ranges(s):
    result = set()
    for match in re.finditer(r"(\d+)(?:-(\d+))?", s):
        a, b = match.groups()
        result.update(range(int(a), int(b or a) + 1))
    return result


def operation(case):
    group, mode, *_ = case.split("/")
    if group == "F":
        return {"immediate": "allocate/deallocate pair", "batch": "allocate/deallocate pair",
                "churn": "one replace", "fresh": "allocation", "reserved": "allocation",
                "warm_alloc": "allocation", "bulk_release": "batch release",
                "reserve_setup": "batch reserve"}[mode]
    if group == "O":
        return "one object create/destroy pair" if mode != "churn" else "one object replacement"
    if group == "C":
        return {"meta_append": "one descriptor append", "meta_traverse": "one descriptor visited",
                "fresh": "allocation", "release": "batch release", "warm": "allocate/deallocate pair",
                "density": "allocate/deallocate pair"}[mode]
    if group == "P":
        return {
            "full": "entire batch lifetime", "release": "batch release",
            "reserve_setup": "batch reserve", "first": "first allocation",
            "growth": "refill allocation", "allocate": "allocation", "first_write": "allocation plus byte write",
            "first_write_full": "allocation plus full Block write", "warm": "allocate/deallocate pair",
            "churn": "one replace and byte write", "sequential_access": "byte write",
            "random_access": "byte write"}[mode]
    if mode.startswith("reclaim"):
        return "batch reclamation"
    if mode in {"lifetime", "cycle_reset", "cycle_release"}:
        return "allocation normalized from batch lifetime"
    return "allocation"


class Study:
    def __init__(self, args):
        self.args = args
        self.out = args.output.resolve()
        self.build = args.build.resolve()
        self.exe = self.build / "benchmarks/allocator/allocator_benchmarks"
        self.diag = self.exe.with_name("allocator_diagnostics")
        self.prefix = ["taskset", "-c", str(args.cpu)]
        self.env = clean_inherit()
        for path in ("execution", "logs", "raw/google_benchmark/formal",
                     "raw/google_benchmark/recheck", "raw/perf", "raw/assembly",
                     "raw/memory_statistics", "raw/pretouch", "raw/tail_latency", "processed"):
            (self.out / path).mkdir(parents=True, exist_ok=True)
        self.commands = self.out / "execution/commands.txt"
        self.log = self.out / "logs/benchmark-run.log"
        self.done = self.out / "execution/completed_cases.json"
        self.completed = json.loads(self.done.read_text()) if self.done.exists() else {}
        self.failures = self.out / "execution/failures.jsonl"

    def run(self, command, file=None, timeout=45):
        command = [str(arg) for arg in command]
        with self.commands.open("a") as f:
            f.write(f"{now()} {shlex.join(command)}\n")
        try:
            result = subprocess.run(command, cwd=ROOT, env=self.env, text=True,
                                    capture_output=True, timeout=timeout)
        except subprocess.TimeoutExpired as error:
            result = subprocess.CompletedProcess(command, 124,
                (error.stdout or b"").decode(errors="replace"),
                (error.stderr or b"").decode(errors="replace") + f"\nTimeout after {timeout}s")
        extra = f"exit={result.returncode}\n{result.stderr}"
        if file:
            file.write_text(result.stdout)
            if result.stderr or result.returncode:
                file.with_suffix(file.suffix + ".log").write_text(extra)
        with self.log.open("a") as log:
            log.write(f"{now()} {shlex.join(command)}\n{extra}\n")
            if result.returncode:
                log.write(result.stdout + "\n")
        return result

    def failure(self, kind, name, status, detail):
        with self.failures.open("a") as f:
            f.write(json.dumps(dict(time=now(), kind=kind, name=name, status=status, detail=detail)) + "\n")

    def catalog(self):
        head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        archive = self.out / "execution/config.json"
        signature = dict(head=head, cpu=self.args.cpu, seed=SEED, samples=self.args.repeats,
                         min_time=self.args.min_time,
                         executable_sha256=hashlib.sha256(self.exe.read_bytes()).hexdigest())
        if self.args.filter:
            signature["filter"] = self.args.filter.pattern
        if archive.exists() and signature != json.loads(archive.read_text()):
            raise RuntimeError("Run inputs changed. Use the original executable or a fresh output directory.")
        result = self.run([*self.prefix, self.exe, "--benchmark_list_tests"])
        if result.returncode:
            raise RuntimeError(result.stderr)
        names = sorted(result.stdout.splitlines())
        if len(names) != len(set(names)) or not names:
            raise RuntimeError("invalid benchmark catalog")
        self.rows = []
        for i, name in enumerate(names):
            family, mode, variant, *parameters = name.split("/")
            self.rows.append(dict(id=f"{i:04d}", case=name, family=family, mode=mode,
                                  variant=variant, parameters="/".join(parameters),
                                  unit=operation(name), seed=SEED))
        if self.args.filter:
            self.rows = [row for row in self.rows if self.args.filter.search(row["case"])]
            if not self.rows:
                raise RuntimeError("No benchmark cases match --filter")
        table(self.out / "MANIFEST.csv", self.rows)
        json_save(archive, signature)

    def experiment(self, row, replicate, mode, min_time):
        key = f"{mode}/{row['id']}-{replicate:02d}"
        base = self.out / "raw/google_benchmark" / key
        if key in self.completed and (self.out / self.completed[key]).exists():
            return True
        attempt = 0
        while base.with_suffix(f".{attempt}.json").exists() or base.with_suffix(f".{attempt}.log").exists():
            attempt += 1
        path = base.with_suffix(f".{attempt}.json")
        command = [*self.prefix, self.exe, f"--benchmark_filter=^{re.escape(row['case'])}$",
                   f"--benchmark_min_time={min_time}s", "--benchmark_repetitions=1",
                   f"--benchmark_out={path}", "--benchmark_out_format=json"]
        result = self.run(command, path.with_suffix(".log"))
        if not result.returncode and path.exists():
            try:
                rows = json.loads(path.read_text())["benchmarks"]
                if (len(rows) == 1 and rows[0]["name"] == row["case"] and
                    not rows[0].get("error_occurred") and rows[0]["cpu_time"] > 0 and
                    rows[0]["ops_per_batch"] > 0):
                    self.completed[key] = path.relative_to(self.out).as_posix()
                    json_save(self.done, self.completed)
                    return True
            except (ValueError, KeyError):
                pass
        self.failure(mode, key, result.returncode, row["case"])
        return False

    def formal(self):
        self.catalog()
        count = len(self.rows) * self.args.repeats
        completed = 0
        rnd = random.Random(SEED)
        for repeat in range(1, self.args.repeats + 1):
            order = self.rows.copy()
            rnd.shuffle(order)
            for row in order:
                ok = self.experiment(row, repeat, "formal", self.args.min_time)
                if not ok:
                    ok = self.experiment(row, repeat, "formal", self.args.min_time)
                completed += 1
                if completed % 50 == 0 or completed == count:
                    print(f"Formal {completed}/{count} attempts completed", flush=True)
                    (self.out / "execution/progress.md").write_text(
                        f"Formal checkpoints {completed}/{count} with {len(self.completed)} successful samples.\n")
        print(f"Formal run finished with {len(self.completed)} recorded samples", flush=True)

    def recheck(self):
        self.catalog()
        with (self.out / "processed/summary.csv").open() as f:
            initial = [r for r in csv.DictReader(f) if r["measurement"] == "formal"]
        noisy = sorted(initial, key=lambda r: -float(r["cv_percent"]))
        chosen = [r["case"] for r in noisy if float(r["cv_percent"]) >= 8][:8]
        critical = (
            "F/immediate/grow/64/16/256/256/lifo", "F/immediate/new/64/16/256/256/lifo",
            "F/immediate/pmr_pool/64/16/256/256/lifo",
            "O/immediate/manual/trivial64/64/8/256", "O/immediate/object/trivial64/64/8/256",
            "C/meta_append/small/4", "C/meta_append/small/5",
            "P/first_write/reserve_on/64/65536/65536/1024/growable",
            "P/first_write/reserve_off/64/65536/65536/1024/growable",
            "P/full/reserve_on/256/262144/26214/1024/growable",
            "P/full/reserve_off/256/262144/26214/1024/growable",
            "P/full/reserve_on/256/262144/262144/1024/growable",
            "P/full/reserve_off/256/262144/262144/1024/growable",
            "D/order/large_first/large5/4096", "D/order/bump_first/large5/4096")
        cases = [r for r in self.rows if r["case"] in set(chosen + list(critical))]
        (self.out / "execution/reruns.txt").write_text(
            "Up to eight highest-CV cases at or above 8%, plus paired decision cases. Five independent repetitions at 0.08s.\n"
            + "\n".join(r["case"] for r in cases) + "\n")
        rnd = random.Random(SEED + 1)
        for repeat in range(1, 6):
            rnd.shuffle(cases)
            for row in cases:
                self.experiment(row, repeat, "recheck", 0.08)
        print(f"Rechecked {len(cases)} cases", flush=True)

    def capture(self, args, path, timeout=60):
        if path.exists() and path.stat().st_size:
            return
        tmp = path.with_suffix(path.suffix + ".partial")
        result = self.run([*self.prefix, self.diag, *args], tmp, timeout)
        if result.returncode == 0:
            tmp.replace(path)
        else:
            self.failure("diagnostic", path.name, result.returncode, result.stderr)

    def diagnostics(self):
        target = self.out / "raw/memory_statistics"
        self.capture(["--chunks"], target / "chunk_layout.csv")
        for count in (1, 4, 5, 16, 64, 256, 1024):
            self.capture(["--metadata-phases", count], target / f"meta_phases_{count}.csv")
        for count in (16, 256, 512, 4096):
            for mix in ("fixed", "mixed_align", "large1", "large5", "large1m"):
                if count == 4096 and mix == "large1m":
                    continue
                for initial in (1024, 4096, 16384):
                    self.capture(["--arena-memory", mix, initial, count],
                                 target / f"arena_{mix}_{initial}_{count}.csv")
        for initial in (1024, 4096, 16384):
            self.capture(["--growth-memory", initial, 8192], target / f"growth_{initial}.csv")
        for bytes, alignment in ((16, 8), (64, 16), (65, 64), (256, 64)):
            for chunk in (64, 256, 1024, 4096):
                for policy in ("grow", "reserve"):
                    self.capture(["--pool-memory", bytes, alignment, chunk, 4101, policy],
                                 target / f"pool_{bytes}_{alignment}_{chunk}_{policy}.csv")
        print("Memory snapshots done", flush=True)

        jobs = []
        for backend in ("new_delete", "mmap"):
            for cap, n, b in ((65536, 65536, 64), (262144, 26214, 256),
                              (262144, 131072, 256), (262144, 262144, 256)):
                for reserve in ("grow", "reserve"):
                    for touch in ("off", "on"):
                        for i in range(5):
                            path = self.out / f"raw/pretouch/{backend}_{cap}_{n}_{reserve}_{touch}_{i}.csv"
                            jobs.append((["--prefault", touch, reserve, backend, cap, n, b], path))
        random.Random(SEED + 2).shuffle(jobs)
        for args, path in jobs:
            self.capture(args, path)
        print("Page-fault and RSS phase diagnostics done", flush=True)

        for path in ("clock", "warm_pool", "pool_bump", "growth_off", "growth_on",
                     "reserved_first_off", "reserved_first_on", "fresh_first_off", "fresh_first_on",
                     "arena_fast", "arena_growth", "arena_large", "arena_reset", "arena_release"):
            self.capture(["--tail", path, 20000], self.out / f"raw/tail_latency/{path}.csv")
        for chunks in (256, 1024, 4096):
            path = f"growth_chunk_{chunks}"
            self.capture(["--tail", path, 4000], self.out / f"raw/tail_latency/{path}.csv")
        print("Raw latency samples done", flush=True)
        self.perf()
        for symbol in ("probe_fixed_alloc", "probe_fixed_free", "probe_manual_create",
                       "probe_manual_destroy", "probe_object_create", "probe_object_destroy",
                       "probe_arena_alloc", "probe_variant_large", "probe_variant_bump",
                       "probe_mod_runtime", "probe_mask_runtime", "probe_mod_constant",
                       "probe_mask_constant"):
            file = self.out / f"raw/assembly/{symbol}.txt"
            if not file.exists():
                self.run(["objdump", "-d", "-C", f"--disassemble={symbol}", self.diag], file)

    def perf(self):
        event_root = Path("/sys/bus/event_source/devices/cpu_core/cpus")
        event_prefix = "cpu_core/" if self.args.cpu in int_ranges(read(event_root)) else ""
        hw = ["cycles", "instructions", "branches", "branch-misses", "cache-references", "cache-misses"]
        events = [f"{event_prefix}{item}{'/' if event_prefix else ''}" for item in hw]
        events += ["page-faults", "minor-faults", "major-faults", "task-clock", "cpu-migrations"]
        path = self.out / "logs/perf-errors.log"
        probe = self.run([*self.prefix, "perf", "stat", "-e", ",".join(events), "--", "true"])
        if probe.returncode:
            path.write_text(probe.stderr)
            events = events[len(hw):]
            soft = self.run([*self.prefix, "perf", "stat", "-e", ",".join(events), "--", "true"])
            if soft.returncode:
                with path.open("a") as f:
                    f.write(soft.stderr)
                self.failure("perf", "all", soft.returncode, "hardware and software probe failed")
                return
        else:
            path.write_text("Hardware and software event probe succeeded. See benchmark-run.log.\n")
        cases = ["fixed_free", "new", "pmr_pool", "object", "manual", "arena_fixed",
                 "arena_large_mix", "large_first", "bump_first", "mod", "mask", "pretouch_on", "pretouch_off"]
        for replicate in range(5):
            order = cases.copy()
            random.Random(SEED + replicate).shuffle(order)
            for case in order:
                output = self.out / f"raw/perf/{case}_{replicate}.csv"
                if output.exists() and output.stat().st_size:
                    continue
                temp = output.with_suffix(".partial")
                r = self.run([*self.prefix, "perf", "stat", "-x", ";", "-e", ",".join(events),
                              "-o", temp, "--", self.diag, "--perf", case, 3000],
                             output.with_suffix(".operations.txt"))
                if r.returncode == 0 and temp.exists() and "operations=768000" in r.stdout:
                    temp.replace(output)
                else:
                    self.failure("perf", output.name, r.returncode, r.stderr)
                    with path.open("a") as f:
                        f.write(r.stderr + "\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--cpu", type=int, default=2)
    parser.add_argument("--repeat", dest="repeats", type=int, default=5)
    parser.add_argument("--min-time", type=float, default=0.02)
    parser.add_argument("--filter", help="Select cases by Python regular expression for formal and recheck")
    parser.add_argument("phase", choices=("formal", "diagnostics", "recheck"))
    args = parser.parse_args()
    if args.filter is not None:
        if args.phase == "diagnostics":
            parser.error("--filter applies to formal and recheck only")
        try:
            args.filter = re.compile(args.filter)
        except re.error as error:
            parser.error(f"invalid --filter: {error}")
    if args.cpu not in os.sched_getaffinity(0):
        raise SystemExit(f"CPU {args.cpu} is outside the current affinity mask")
    study = Study(args)
    with (study.out / "execution/run.lock").open("a") as lock:
        fcntl.flock(lock.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        getattr(study, args.phase)()


if __name__ == "__main__":
    main()
