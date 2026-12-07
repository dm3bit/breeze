# BT11P.5.2b — Scheduler-only performance and memory

This experiment retains both accepted schedulers unchanged. It follows the
BT11P.5.1 standalone strict C17 build, fingerprint, affinity, log and CSV
runner conventions. No behavior tree execution or production changes occur.

## Reproduce

```sh
python3 scripts/run_bt11p5_2.py --quick --cpu 0
python3 scripts/run_bt11p5_2.py --verify-only --sanitizers
python3 scripts/run_bt11p5_2.py --cpu 0 --counts 1000 10000 100000 --frames 120 --repeats 3
```

Choose an available CPU, or omit affinity. Use a performance power profile for
acceptance. `--cc clang`, `--warmup`, and `--out` are supported. Quick mode
uses 1000 agents, 30 measured calls and one repetition. Verification mode
uses 19 and 257 agents, 31 measured calls and one repetition; sanitizer
latencies are not performance evidence.

## Protocol

Each repetition measures three modes in rotated order, in separate processes.
The mixed assignment matches BT11P.5.1 exactly; full and low assign all agents
period 1 and 30 respectively, with balanced phase ordinals. Consecutive frames
advance by one; skipped progression advances by 31 every fifth call, by 3
every third call otherwise, and by 1 on remaining calls. The first frame is
zero. Warmup advances the same schedule before measured calls. No scheduler
reset occurs between calls. A monotonic clock surrounds each collection only;
construction, allocation of caller buffers, validation, hashing and output
are outside the measured collection interval. Every returned index is consumed
and checked for range. Per-run set digests, counts and extrema must match the
reference; ordered output also matches an order-dependent digest. Hashes are
probabilistic checks, supplementary to the existing exact differential suite.
Reading due indices after each call affects cache state; results characterize
this warmed scheduler-only workload, not cold-cache or end-to-end behavior.
Timer and call overhead are included (not subtracted).

Construction time is one init call per process; reference init validates and
borrows prefilled slots, grouped init sorts and copies them. Slot generation,
destruction and caller allocations are excluded. Grouped slots are freed
before warmup. Persistent bytes are requested array sizes plus scheduler
struct (reference includes borrowed slots), not RSS or allocator overhead.
Temporary explicit bytes count the constructor's entry array, excluding
implementation-specific qsort scratch and allocator overhead. Input slot
bytes are reported separately: peak explicitly accounted construction bytes
for grouped = persistent + temporary + input; for reference = persistent.
Output storage and measurement sample storage are separate caller allocations.
No steady-state scheduler allocations appear in the unchanged source;
this benchmark does not intercept malloc/free or measure actual peak RSS.

## Outputs and interpretation

- `raw.csv`: construction, memory, workload counts, digests, latency statistics,
  matched mean speedup and ns per due agent for each run.
- `samples.csv`: every measured collection latency in sequence.
- `summary.csv`: median of per-run statistics (not pooled percentiles).
- Compiler flags, CPU affinity, source fingerprints, host metadata and logs.

P95/P99 use nearest rank; 120 samples give limited tail resolution. Increase
frames for tail investigations. Compare speedups only within identical
population, distribution and progression. The skipped workload intentionally
includes full-period jumps and therefore increases the number of due agents;
it is not directly comparable to consecutive-frame latency without considering
that change. Negative speedups are valid evidence. No production change or
scheduler optimization should be inferred from this experiment alone.
