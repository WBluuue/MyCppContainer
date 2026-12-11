# Allocator data and provenance

The measured headers and tests are from `allocator-baseline`
(`7e57e86e19e1c033151b78bf51cd926a5f2a9ccf`). The measured worktree had
`5f4ddbb07d6c2cb223df1965cec04d8276e38b34` at HEAD and included the
benchmark sources. [Core integrity record](core-integrity.txt) ·
[Measured source hashes](measured-source.sha256)

| Evidence | Location |
| --- | --- |
| 352 formal workloads | [Case manifest](MANIFEST.csv) |
| 1760 formal and 115 recheck run records | [Run-level CSV](all_cases.csv) |
| CPU and wall distributions, including 23 longer rechecks | [Summary](summary.csv) · [Recheck selection](reruns.txt) |
| Allocation counts, live bytes, held bytes, and utilization | [Memory tables](memory_utilization.csv) · [Growth](growth_memory.csv) · [Chunk layout](chunk_layout.csv) |
| Pre-touch phase timing, faults, RSS and request counts | [Individual phase runs](pretouch_phase_runs.csv) · [Phase medians](pretouch_phases.csv) · [Diagnostic lifetimes](pretouch_diagnostic_lifetime.csv) |
| Single-operation latency | [Quantiles with sample counts](tail_latency.csv) |
| Process counters and compiler output | [perf events](perf_process.csv) · [Assembly probes](assembly/) |
| Original environment and validation | [Environment and compile commands](environment.md) · [Publication validation](validation.md) |
| All raw measurements and logs | [Raw evidence ZIP](raw-evidence.zip) · [SHA-256 file](raw-evidence.zip.sha256) |

The public ZIP is **4,068,393 bytes** and contains all 1,875 performance
JSONs, 292,000 tail samples, phase and memory CSVs, raw perf output, assembly,
and measurement and validation logs. Its SHA-256 is
`f7edaedb72907a644f2aca3fa1d68a212364079f703260128d19aad5d0d3df38`.
Paths in the CSV `raw` column are relative to the root of the extracted ZIP.
The ZIP also contains the manifest and completion checkpoint used by the
analysis script.

As with the container publication, the public copy replaces host names and
private absolute paths in metadata and logs. All Google Benchmark
`benchmarks` arrays were checked for equality against the original archive.
Published CSVs use LF line endings. Their cell values match the regenerated
tables from the public archive.
The original handoff ZIP remains local. Its SHA-256 is
`e22f42329f6fecb6eb3e21e8c6f97bc23e7afa213ff9a3340c2f09ed0b4893df`.
Its additional contents are the original path and host metadata, source
snapshots, and handoff documents. Published source, figures, statistics,
and commands are available directly in the repository.
[Verify and regenerate summaries](../README.md#replay-the-published-data)
