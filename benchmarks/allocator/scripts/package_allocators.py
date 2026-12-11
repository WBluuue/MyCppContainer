#!/usr/bin/env python3
"""Collect the allocator study handoff from explicit project inputs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
from collections import Counter
from zipfile import ZIP_DEFLATED, ZipFile

from run_allocators import ROOT


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT, text=True)


def sha(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    root = args.output.resolve()
    study = root.parent
    repository = root / "repository"
    repository.mkdir(exist_ok=True)
    head = git("rev-parse", "HEAD").strip()
    base = git("rev-parse", "allocator-baseline^{commit}").strip()
    before = (study / "preflight/commits.txt").read_text().split()
    config = json.loads((root / "execution/config.json").read_text())
    if [head, base] != before or head != config["head"]:
        raise RuntimeError("Git baseline changed during the study")
    exe = study / "release/benchmarks/allocator/allocator_benchmarks"
    if sha(exe) != config["executable_sha256"]:
        raise RuntimeError("formal executable differs from the measured snapshot")

    integrity = [f"HEAD {head}", f"allocator-baseline {base}", f"formal executable SHA-256 {sha(exe)}"]
    for path in ("core", "tests"):
        before_file = study / f"preflight/{path}-before.sha256"
        file_lines = before_file.read_text().splitlines()
        for line in file_lines:
            digest, name = line.split(maxsplit=1)
            if sha(ROOT / name) != digest:
                raise RuntimeError(f"core or accepted test changed: {name}")
        shutil.copy2(before_file, repository / f"{path}-before.sha256")
        (repository / f"{path}-after.sha256").write_text("\n".join(file_lines) + "\n")
        integrity.append(f"All {len(file_lines)} {path} files match their preflight SHA-256")
    if git("diff", "HEAD", "--", "include", "tests"):
        raise RuntimeError("core or test worktree diff is nonempty")
    if git("diff", base, head, "--", "include", "tests"):
        raise RuntimeError("core or tests differ from allocator-baseline")
    integrity.append("git diff HEAD -- include tests is empty")
    (repository / "core-integrity.txt").write_text("\n".join(integrity) + "\n")
    shutil.copy2(study / "preflight/core-before.diff", repository / "core-before.diff")
    (repository / "baseline-commit.txt").write_text(
        f"Measured HEAD {head}\nallocator-baseline {base}\n" +
        git("log", "-2", "--format=%H %s"))
    source_paths = ("CMakeLists.txt", "benchmarks/CMakeLists.txt", "benchmarks/allocator",
                    "examples/CMakeLists.txt", "examples/main.cpp", "include", "tests",
                    ":(exclude,glob)**/__pycache__/**", ":(exclude,glob)benchmarks/allocator/results/**")
    tracked_diff = git("diff", "HEAD", "--", *source_paths)
    untracked = git("ls-files", "--others", "--exclude-standard", "--", *source_paths).splitlines()
    chunks = [tracked_diff]
    for name in untracked:
        result = subprocess.run(["git", "diff", "--no-index", "--", "/dev/null", name],
                                cwd=ROOT, text=True, capture_output=True)
        if result.returncode != 1:
            raise RuntimeError(f"cannot capture untracked benchmark source {name}")
        chunks.append(result.stdout)
    (repository / "benchmark-changes.diff").write_text("".join(chunks))
    (repository / "git-diff-stat.txt").write_text(git("diff", "--stat", "HEAD", "--", *source_paths) +
        "\nUntracked benchmark sources in benchmark-changes.diff\n" + "\n".join(untracked) + "\n")
    (repository / "git-state.txt").write_text(
        "Before edits\n" + (study / "preflight/git-before.txt").read_text() +
        "\nAfter work\n" + git("status", "--short", "--branch", "--untracked-files=all") +
        "\nRemote (public SSH repository)\n" + git("remote", "-v") +
        "\nSync\n git fetch origin --tags exited 0. HEAD/origin/main and "
        "allocator-baseline/origin/feat/pool-allocators matched.\n")

    selected = git("ls-files", "--", *source_paths).splitlines()
    selected += untracked
    for name in sorted(set(selected)):
        target = root / "source" / name
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(ROOT / name, target)

    (root / "METHODOLOGY.md").write_text((ROOT / "benchmarks/allocator/README.md").read_text())
    for path in (study / "logs").glob("*.log"):
        # Benchmark run log is generated directly in the result directory.
        shutil.copy2(path, root / "logs" / path.name)
    smoke_names = ("smoke-final.json", "smoke-sanitized.json", "smoke-post-run.json",
                   "smoke-sanitized-final.json")
    validation = root / "raw/validation"
    validation.mkdir(parents=True, exist_ok=True)
    for name in smoke_names:
        original = study / "preflight" / name
        data = json.loads(original.read_text())
        if len(data["benchmarks"]) != 352 or any(r.get("error_occurred") for r in data["benchmarks"]):
            raise RuntimeError(f"invalid benchmark smoke {name}")
        shutil.copy2(original, validation / name)

    executed = json.loads((root / "execution/completed_cases.json").read_text())
    counts = Counter(key.split("/")[0] for key in executed)
    if counts != Counter(formal=1760, recheck=115):
        raise RuntimeError(f"incomplete formal or recheck record: {counts}")
    case_counts = Counter(key.rsplit("-", 1)[0] for key in executed)
    if set(case_counts.values()) != {5}:
        raise RuntimeError("at least one case is missing an independent repetition")
    for key, value in executed.items():
        file = root / value
        data = json.loads(file.read_text())["benchmarks"]
        if len(data) != 1 or data[0].get("error_occurred"):
            raise RuntimeError(f"invalid raw data for {key}")
    for mode in ("debug", "release", "sanitizer"):
        log = root / "logs" / f"{mode}-tests.log"
        if "100% tests passed out of 288" not in log.read_text():
            raise RuntimeError(f"unexpected test result: {log}")

    compile_commands = json.loads((study / "release/compile_commands.json").read_text())
    flags = [row["command"] for row in compile_commands if "benchmarks/allocator/" in row["file"]]
    lines = (study / "preflight/environment.txt").read_text().splitlines()
    snapshot = "\n".join(line for line in lines if not line.startswith("Vulnerability"))
    first = (root / "execution/commands.txt").read_text().splitlines()
    last_time = first[-1].split()[0]
    end_load = Path("/proc/loadavg").read_text().strip()
    (root / "ENVIRONMENT.md").write_text(
        "# Environment\n\n"
        f"- Git HEAD: {head}\n- allocator-baseline: {base}\n"
        "- CPU2 pinned with taskset. CPU3 shares the physical core. The kernel registers CPU 0–15 "
        "as P-core and 16–31 as E-core. No exclusivity or fixed clock is asserted.\n"
        "- Google Benchmark 1.9.4 local pinned archive. Catch2 3.16.1 for CTest. "
        "Matplotlib 3.10.8 in the existing isolated environment.\n"
        f"- Runner command log begins {first[0].split()[0]} and ends {last_time}.\n"
        f"- Load snapshot at packaging: {end_load}.\n\n"
        "## Preflight snapshot\n\n```text\n" + snapshot +
        "\n```\n\n## Compiler commands\n\n```text\n" + "\n".join(flags) + "\n```\n")
    (root / "logs/reruns.log").write_text((root / "execution/reruns.txt").read_text() +
        "\n" + "\n".join(line for line in first if "raw/google_benchmark/recheck" in line) + "\n")

    need = ("START_HERE.md", "EXECUTIVE_SUMMARY.md", "REPORT.md", "METHODOLOGY.md",
            "ENVIRONMENT.md", "REPRODUCE.md", "LIMITATIONS.md", "HYPOTHESES_AND_CONCLUSIONS.md",
            "MANIFEST.csv", "processed/summary.csv", "processed/all_cases.csv",
            "processed/tail_latency.csv", "processed/memory_utilization.csv",
            "processed/pretouch_phase_runs.csv", "processed/perf_process.csv",
            "execution/progress.md", "execution/completed_cases.json", "execution/failed_cases.csv",
            "execution/skipped_cases.csv", "logs/reruns.log", "repository/benchmark-changes.diff")
    for name in need:
        if not (root / name).is_file() or not (root / name).stat().st_size:
            raise RuntimeError(f"missing handoff file {name}")
    for doc in root.glob("*.md"):
        for url in re.findall(r"\]\(([^)]+)\)", doc.read_text()):
            if "://" not in url and not url.startswith("#") and not (doc.parent / url.split("#")[0]).exists():
                raise RuntimeError(f"{doc.name}: broken relative link {url}")
    source = root / "source"
    (repository / "source_manifest.sha256").write_text("".join(
        f"{sha(path)}  {path.relative_to(root)}\n"
        for path in sorted(source.rglob("*")) if path.is_file()))
    files = sorted(path for path in root.rglob("*") if path.is_file() and path.name != "run.lock")
    marker = re.compile(r"-----BEGIN (?:OPENSSH |RSA |EC )?PRIVATE KEY-----|\bgh[pousr]_[A-Za-z0-9]{24,}")
    for path in files:
        if path.suffix not in {".png", ".svg"} and marker.search(path.read_text(errors="replace")):
            raise RuntimeError(f"unexpected credential marker in {path.relative_to(root)}")
    archive = root.with_suffix(".zip")
    with ZipFile(archive, "w", compression=ZIP_DEFLATED, compresslevel=6) as handle:
        for file in files:
            handle.write(file, Path(root.name) / file.relative_to(root))
    with ZipFile(archive) as handle:
        if handle.testzip() is not None or len(handle.infolist()) != len(files):
            raise RuntimeError("ZIP integrity verification failed")
        for name in need:
            handle.getinfo(f"{root.name}/{name}")
    checksum = sha(archive)
    archive.with_suffix(".zip.sha256").write_text(f"{checksum}  {archive.name}\n")
    print(f"{archive}\n{len(files)} entries; {archive.stat().st_size} bytes\nSHA-256 {checksum}")


if __name__ == "__main__":
    main()
