# BT11P.5.2b.1 — Ordered scheduler refinement

This experiment retains the BT11P.5.2a heap algorithm as `grouped_ordered`,
with the original reference and direct modes. All modes share construction,
bucket selection and the existing output contract. No production changes.

- `grouped_ordered_fast`: emit a sole selected sorted run directly; otherwise
  count selected indices and emit `[0, count)` if the entire population is due.
  Fall back to the original heap for other selections.
- `grouped_ordered_small`: the same shortcuts, followed by a cached-head linear
  minimum search for 2–4 selected runs. Remove exhausted runs by swapping in
  the last active run; copy the last remaining run. Fall back to the heap for
  larger partial selections. Four is an experimental structural choice based
  on the four-frequency fixture, not a calibrated hardware threshold.

Buckets partition the population and each bucket is sorted by index. Thus a
single run is already ordered, and a full selection necessarily contains every
index exactly once. The small merge emits the least current head at each step;
removing exhausted runs cannot change the ordering. No runtime allocation or
persistent storage is added; the small merge uses four uint32_t stack heads.
The constructor and error checks are unchanged. The heap control shares the
modified collector, so compiler code layout can differ from the previous build.

The existing exact differential suite runs for each ordered mode with the same
random seed, plus partial selections with 2–5 runs. Each mode is checked against
the reference, including skipped frames, sparse periods, invalid calls and
output boundaries. The direct mode is also checked in each suite.

## Reproduce

```sh
python3 scripts/run_bt11p5_2.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_2.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_2.py --cc gcc --cpu 0 --counts 1000 10000 100000 --warmup 30 --frames 120 --repeats 3
```

The existing runner now includes five modes; quick, verification and full
runs contain 30, 60 and 270 rows respectively. Output directories use
`bt11p5_2b1-`. `speedup_vs_heap` is computed within each matched repetition;
`speedup` remains relative to the reference. Rotation is generalized to five
modes; three repetitions do not cover all possible starting positions (use
five for a complete rotation if needed). Output digests still require exact
ordered agreement for all ordered modes and set agreement for direct mode.
Fingerprint manifest updated for the changed sources.

## Acceptance

Require exact differential and sanitizer passes. Compare matched mean and
P95/P99 latencies, especially full frequency, low consecutive, mixed consecutive
and skipped workloads. Construction and persistent memory should remain
unchanged. The fast mode isolates structural shortcuts; compare small against
fast to assess the additional merge policy. No universal speedup is assumed;
retain the heap control and investigate regressions rather than changing
semantics. Container measurements are smoke-test evidence only, not target
hardware acceptance. No runtime integration or dynamic membership in scope.
