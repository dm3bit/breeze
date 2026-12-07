# BT11P.3a — Contiguous compact populations

Experimental benchmark only. Production sources and the BT11P.2d executor
are unchanged. The runner checks all accepted production and previous
experimental fingerprints before building.

## Variants

All variants call the same `bt11p2d_tick` in the same executable, use the
same immutable 32-node guard, 160-byte typed state, 32-byte header (trace
OFF), 200-byte application context, and deterministic inputs. The app
contexts remain a separate contiguous array. The instance state pointer and
context pointer are intentionally retained. No update scheduling, prefetch,
bit-packing, callback or behavior changes are introduced.

| Name | Allocation | Lookup |
|---|---|---|
| compact (V3a) | Individual heap allocation | order[i], pointers[j] |
| contiguous_ptr (V4a) | Single malloc-backed slot block | order[i], pointers[j] |
| contiguous_index (V4b) | Single slot block | order[i], backing + j * stride |
| contiguous_linear (V4c) | Single slot block | Linear offset, no order/pointer array |

V4c only supports sequential traversal: shuffled V4c is deliberately not a
benchmark case. V3a and V4a share the exact same timed loop. V4b retains the
order array even for sequential order to isolate pointer-table removal. V4c
advances the byte offset by stride each visit. The stride is obtained from the
actual compact instance size; this does not assume a compiler-specific
constant multiplication optimization.

## Storage lifecycle

`bt11p3a_storage.c` includes the fingerprinted `bt11p2d.c` once to access its
private layout without changing previously distributed files. The runner
compiles the wrapper **instead of** compiling `bt11p2d.c` independently.
This is a benchmark-only integration technique, not a proposed production API.

`bt11p3a_init` checks non-null tree/context/storage, capacity and alignment
before writing a caller-owned slot. The caller must validate the immutable
tree once (`bt11p2c_compatible`) and keep it and its context alive. Storage
must be malloc-backed, non-overlapping, aligned and stable while initialized.
The initializer clears the header, trace sink, typed state and cursors.
`bt11p3a_fini` delegates to compact abort so active actions are cancelled
before storage is released/reused. It does not free or mark a slot dead.
Do not call `bt11p2d_destroy` on a caller-owned slot. Do not initialize over a
live instance or tick a logically released slot without reinitializing it.
There is no free-list, generation handle or pool growth in this experiment.

The benchmark checks stride and multiplication before allocating the backing
block. All live slots are finalized before the block is freed. Construction,
warmup, destruction, digest calculation and backing allocation are outside
the measured interval. The timer measures input updates, ticks and ordinary
per-visit status/lifecycle checks, not full game simulation.

## Verification

The inherited targeted tests retain their heap-backed compact reference.
The interleaved checker now runs 32 generic/contiguous compact pairs for
1024 visits each, compares meaningful state fields including active wait
payloads, application counters and ordered trace events, and periodically
aborts each pair. It verifies 32 paired reuse ticks and 32 additional reuse
ticks before attaching new trace sinks, so stale trace context cannot silently
survive reinitialization. Null, undersized and misaligned initialization is
rejected without touching the poisoned backing bytes. The trace reentry
checker also verifies that finalization returns BUSY on a busy object.

All benchmark variants/traversal orders must agree on status, application
and destruction checksums for matching counts and sweep counts. The analyzer
also checks identical instance, state and application layouts, and reports
actual requested array sizes in `storage.csv`. These are not RSS or physical
heap allocation sizes: allocator metadata, rounding and shared tree storage
are excluded.

## Running

From the BT11.5 repository with the experimental sources installed:

```
python3 scripts/run_bt11p3a.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p3a.py --cpu 0 --cc gcc
python3 scripts/run_bt11p3a.py --cpu 0 --cc clang
```

Run compiler experiments separately. Maintain the performance power profile
and the same core affinity across comparisons. Default counts: 1k, 10k,
100k; four timing repetitions, three independent counter repetitions at
largest count. Seven valid cases per population, 84 timing processes and
21 counter processes per compiler. `--counts 100000` selects 28 timing
and 21 counter processes. Quick mode defaults to one counter repetition;
use `--repeats 1` for a seven-timing-process diagnostic. `--no-counters` skips
profiling, `--sanitizers` adds sanitizer differential builds, and
`--verify-only --sanitizers` verifies without population measurements.

Matching variants are adjacent; block order is reproducibly randomized,
variant order rotates through every position once per complete cycle and
reverses on the next cycle. Four default repetitions balance sequential
positions; shuffled has three positions, so the fourth repetition repeats one
position. As before: 256 warmup sweeps; normal timing sweeps cover at least
2M visits (minimum 8 sweeps), counter sweeps at least 4M visits (minimum 16).
Counters exclude warmup and are collected separately from ordinary timings.
Unavailable events are omitted, not fabricated. The runner collects endpoint
frequency/thermal readings, not sustained frequency or temperature.

## Reports and interpretation

`summary.csv` and `ratios.csv` cover median timings and paired ratios.
Primary comparisons: `contiguous_ptr/compact` isolates allocation placement;
`contiguous_index/contiguous_ptr` isolates removal of the pointer table;
`contiguous_linear/contiguous_index` isolates removal of the order array
and linear iteration (sequential only). Also report direct/cumulative
comparisons and shuffled/sequential penalty for the first three layouts.
`layout.csv`, `storage.csv`, `raw.csv`, `counter_summary.csv`, `counters.csv`,
`environment.csv`, `metadata.json`, `manifest.json` and raw logs are retained.
Regenerate with `--analyze <result-dir>`. No exact statistical equivalence
claim is implied by a noisy or smoke comparison.

All variants still use the same 200-byte application context and internal
state pointer; combining storage and compacting application state are later
experiments. Contiguous storage is stable, but this benchmark does not test
fragmented long-running pools, concurrent access, relocation, or real game
workloads. The experimental executor only supports the validated guard and
its bounded differential tests, not arbitrary behavior-tree definitions.
