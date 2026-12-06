# BT7.3 — Allocation and memory consumption

Linux development-only benchmark; no production changes. Requires the BT7.2
`run_agents.py` helper module and existing benchmark CMake setup. The C probe
uses POSIX `clock_gettime`, Linux `/proc/self/smaps_rollup`, and the allocator's
`malloc_usable_size` (tested with glibc). It includes private headers only to
report exact requested sizes for this implementation. Do not treat these
implementation details as public API.

Run from the repository root:

```sh
python3 scripts/run_alloc.py --cpu 0 --cc gcc
python3 scripts/run_alloc.py --cpu 0 --cc clang
```

Quick run:

```sh
python3 scripts/run_alloc.py --cpu 0 --counts 1000 --repeats 1
```

The full matrix includes 72 cases per compiler, each in three fresh processes
by default. Each timing process discards one warm-up and records seven complete
batches using monotonic wall time. Each batch is normalized by the number of
operations; the summary reports the median of the process medians. The
between-process range divided by the median is flagged above 5%, and the
within-process range divided by the median above 10%. These are heuristic
stability thresholds, not ubench confidence intervals or statistical tests.
RSS probes report medians and ranges, not timing confidence. Failures and
missing RSS are INCOMPLETE. Fewer than three repetitions are SMOKE.

| Workload | Topology |
|---|---|
| stateless | One successful condition |
| action | One running action |
| wide | Memory sequence, 1024 successful conditions, one running action |
| parallel | ALL with 64 running actions |
| payload | One running action, 4096-byte aligned application state touched on enter |

| Mode | Timed work |
|---|---|
| tree | Builder creation, appends, finalization, builder destruction (1000 definitions per batch); finalized tree destruction outside timer |
| create | Bulk instance allocation and initialization plus pointer stores; destruction outside timer |
| destroy_inactive | Destroy never-ticked population, including pointer clearing; allocation outside timer |
| destroy_active | Destroy population after one tick, including abort callbacks and pointer clearing; allocation and activation outside timer |
| churn | Alternating create and destroy, no activation; allocator can reuse addresses |
| footprint | No timing; memory snapshots before creation, after creation, after activation, after destruction |

Counts default to 1,000/10,000/100,000; payload is capped at 10,000 (~42 MB
requested), stateless active destruction omitted. The wide workload is an
intentional topology stress test, not representative of ordinary agents.
Allocation samples are warm allocator measurements, not first allocation
latency. The footprint probe runs in a fresh process without timing warm-up.
Exit callbacks check the abort reason, and each phase checks total exit counts.

Requested bytes = instance header + alignment padding + execution state.
Tree requested bytes = tree header + node array; temporary builder allocations
excluded. Usable allocator bytes are summed over live instance allocations;
usable slack is not total allocator metadata. Pointer array bytes are separate.
RSS deltas include allocator pages and incidental process changes and may differ
from requested or usable bytes; RSS after free may remain high due to retention.
The pointer array and shared tree exist before the RSS baseline, and pointer
array pages are touched before the baseline. No application context allocations
are included. The payload is written on activation, but creation can already
fault in its pages because allocations are adjacent. Do not infer exact
per-instance physical memory or memory leaks from RSS alone.

Raw CSVs, exit codes, logs, compiler flags, hashes and summary are preserved in
`benchmark-results/bt73-*`. Reanalyze with `--analyze <directory>`. The runner
uses separate builds and does not modify system power settings or production code.
