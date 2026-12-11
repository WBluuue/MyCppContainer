# Baseline data

The container and test source used on December 4, 2026 was
`97f239db7d91329cbe602bdc31d03d6656dd28b4`, the commit referenced by
`smallvector-baseline`. The benchmark implementation was in the worktree.
[Source hashes](source_manifest.sha256) identify the exact measured CMake and C++
inputs independently of the later publication commit.

| Measurement | Raw Google Benchmark JSON | Summary |
| --- | --- | --- |
| Formal baseline, 844 cases × 5 repetitions | [baseline.json](raw/baseline.json) | [benchmark_summary.csv](benchmark_summary.csv) |
| Longer recheck in a separate process, 56 cases × 5 repetitions | [recheck.json](raw/recheck.json) | [recheck_summary.csv](recheck_summary.csv) |
| Smoke, 50 cases across all four implementations | [smoke.json](raw/smoke.json) | [catalog.csv](catalog.csv) for case metadata |

The public JSON copies redact the hostname and express the executable path
relative to the repository root. Every entry in the `benchmarks` arrays is
identical to the local originals, including per-repetition values, iteration
counts and Google Benchmark aggregates. Text records use repository-relative
paths in place of the private checkout path. The original local JSON hashes
are included below for provenance.

| Original file | SHA-256 |
| --- | --- |
| `raw/baseline.json` | `318c11abc234d1a5cd589ad47e6a1f96f6f7db66fd24c289e5d87e1bd72ab014` |
| `raw/recheck.json` | `b000a9329f2f620111a59bdb57ee963cffaa00aa959f3c6471fe44fe9f816149` |
| `raw/smoke.json` | `4f3c93bf2741f2f6cd14977c3faed345d173275dcf20a2c0c655d169f887bc6a` |

- [Environment and compiler flags](environment.txt), [measurement command](commands.txt), [Git identity](git_baseline.txt)
- [Correctness runs](correctness.txt), [instrumented fixture smoke](benchmark_smoke_sanitized.txt)
- [Object operation counts](operation_counts.csv), [capacity trajectories](capacity_growth.csv), [object layout](object_layout.csv), [string storage observation](string_layout.csv)
- [Process-wide perf counters](perf_results.txt), [assembly excerpts](assembly_notes.md)
- [Original analysis in Chinese](benchmark_report.md), [Chinese analysis handoff](CHAT_HANDOFF.md)
- [English analysis](../README.md), [methodology](../methodology.md)

From the repository root, verify the published CSVs against their raw samples:

```sh
python3 benchmarks/container/scripts/verify_results.py docs/benchmarks/container/data
```

The original local ZIP remains part of the measurement record. The public
edition is the redacted JSON and supporting files above. To regenerate the
summaries or package a copy of the public inputs, use the
[replay commands](../reproduce.md#replay-the-published-data).

The source manifest records historical paths. Verify it against publication
commit `0797fb2` in an isolated directory:

```sh
source_snapshot=$(mktemp -d)
manifest="$PWD/docs/benchmarks/container/data/source_manifest.sha256"
git archive 0797fb2 | tar -x -C "$source_snapshot"
(cd "$source_snapshot" && sha256sum --check "$manifest")
```
