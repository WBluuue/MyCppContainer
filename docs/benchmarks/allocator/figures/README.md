# Allocator figure index

The 23 charts were generated from the recorded data. Formal timing plots use
the median CPU time across five independent runs with min–max bars. The unit
in each chart applies to its plotted workload. Diagnostic charts show their
separately labelled units and timing scopes. Rechecks remain available in the
data files. SVG copies trim generated trailing whitespace.
[Methodology](../methodology.md) · [Report](../README.md)

| View | SVG | PNG | Data |
| --- | --- | --- | --- |
| FixedBlockPool immediate reuse | [SVG](fixed-reuse.svg) | [PNG](fixed-reuse.png) | [FixedBlockPool](../data/fixed_block_pool.csv) |
| Block size sweep | [SVG](fixed-size.svg) | [PNG](fixed-size.png) | [FixedBlockPool](../data/fixed_block_pool.csv) |
| LIFO, FIFO and random return | [SVG](fixed-order.svg) | [PNG](fixed-order.png) | [FixedBlockPool](../data/fixed_block_pool.csv) |
| Reserve vs grow and Chunk size | [SVG](fixed-reserve.svg) | [PNG](fixed-reserve.png) | [FixedBlockPool](../data/fixed_block_pool.csv) |
| ObjectPool and manual object lifetime | [SVG](object.svg) | [PNG](object.png) | [ObjectPool](../data/object_pool.csv) |
| Fourth-to-fifth descriptor boundary | [SVG](chunk-boundary.svg) | [PNG](chunk-boundary.png) | [Chunk timings](../data/chunk_management.csv) |
| Chunk metadata traversal | [SVG](chunk-traversal.svg) | [PNG](chunk-traversal.png) | [Chunk timings](../data/chunk_management.csv) |
| End-to-end Chunk Pools | [SVG](chunk-end-to-end.svg) | [PNG](chunk-end-to-end.png) | [Chunk timings](../data/chunk_management.csv) |
| Pool object size and metadata footprint | [SVG](chunk-density-layout.svg) | [PNG](chunk-density-layout.png) | [Chunk layout](../data/chunk_layout.csv) |
| Metadata-only creation and destruction | [SVG](metadata-lifetimes.svg) | [PNG](metadata-lifetimes.png) | [Phase timings](../data/metadata_phases.csv) |
| Arena fixed-size and mixed-alignment allocation | [SVG](arena-batches.svg) | [PNG](arena-batches.png) | [Arena timings](../data/arena_allocator.csv) |
| Arena reset and release | [SVG](arena-reclaim.svg) | [PNG](arena-reclaim.png) | [Arena timings](../data/arena_allocator.csv) |
| Arena modulo vs bit-mask | [SVG](arena-alignment.svg) | [PNG](arena-alignment.png) | [Arena variants](../data/arena_variants.csv) |
| Arena Large-first vs Bump-first | [SVG](arena-order.svg) | [PNG](arena-order.png) | [Arena variants](../data/arena_variants.csv) |
| Arena fixed vs geometric growth | [SVG](arena-growth.svg) | [PNG](arena-growth.png) | [Arena variants](../data/arena_variants.csv) |
| Arena live payload and held storage | [SVG](memory-arena.svg) | [PNG](memory-arena.png) | [Arena memory](../data/arena_memory.csv) |
| Growth strategy upstream allocation counts | [SVG](growth-memory.svg) | [PNG](growth-memory.png) | [Growth memory](../data/growth_memory.csv) |
| Pre-touch allocation, first write and warm reuse | [SVG](pretouch-phases.svg) | [PNG](pretouch-phases.png) | [Pre-touch timings](../data/pretouch.csv) |
| Pre-touch setup, first allocation and refill | [SVG](pretouch-growth.svg) | [PNG](pretouch-growth.png) | [Pre-touch timings](../data/pretouch.csv) |
| Pre-touch whole lifetime and partial utilization | [SVG](pretouch-lifetime.svg) | [PNG](pretouch-lifetime.png) | [Pre-touch timings](../data/pretouch.csv) |
| Pre-touch first-write phase faults | [SVG](pretouch-faults.svg) | [PNG](pretouch-faults.png) | [Phase medians](../data/pretouch_phases.csv) |
| Pre-touch RSS at partial and full utilization | [SVG](pretouch-rss.svg) | [PNG](pretouch-rss.png) | [Phase medians](../data/pretouch_phases.csv) |
| Single-operation latency and timer baseline | [SVG](tail-latency.svg) | [PNG](tail-latency.png) | [Quantiles](../data/tail_latency.csv) |
