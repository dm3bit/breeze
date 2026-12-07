# BT11P.5.3c.2b — Recovery performance and memory

This experiment changes no scheduler or production implementation. It reuses the accepted
BT11P.5.3c.2a verification runner and BT11P.5.2b timing/reporting protocol.

## Workloads

Balanced ordinal assignment, periods 1/2/6/30, lateness 0/1/3/10 frames respectively.
Mixed, full and low frequency distributions, population 1k/10k/100k. Warmup is consecutive
and unrestricted, and is verified but excluded from timing aggregates. Frame numbers start at zero.
The normal budget is ceil(1.3 * mean cycle arrivals), at least the ordinary peak and capped at
population size. Overload uses floor(0.75 * mean). These are experimental parameters.

- steady: consecutive frames, normal budget.
- short_gap: advance by five at measured collection floor(frames/4).
- long_gap: advance by 31 at that collection.
- repeated_gaps: advances by five and 31 alternately at measured indices 5,20,35,50,...
- overload: consecutive frames, insufficient budget (mandatory work can exceed it).
- unrestricted: repeated gaps with population-sized budget.

Strict grouped is a control, not equivalent to bounded recovery. Its recovery-specific sample
fields are zero placeholders, not measurements; summary recovery metrics are blank. Strict
arrival counts match recovery arrivals, and ordered results match in warmup, steady and unrestricted
scenarios. The two recovery variants must match every sample's ordered digest, all statistics,
previous backlog and inferred fast-path eligibility. The unchanged differential suite independently
checks exact output and pending state. No behavior trees are executed.

## Timing and storage

CLOCK_MONOTONIC around collection only; consume all output indices outside the interval and
emit samples after the run. Three modes rotate across repetitions. Construction includes scheduler
initialization and reference workspace allocation, excluding input/output preparation. Unfaulted
malloc pages and libc allocation behavior can influence construction times.

Report mean, median, nearest-rank P95/P99 and maximum, both overall and for gap, consecutive,
backlog-at-entry, clean consecutive and inferred slow-path collections. Categories overlap;
clean means no backlog at either boundary, and ordinary includes backlog recovery on consecutive
frames. Fast eligibility is inferred from the accepted implementation's predicate, not instrumentation.
One isolated gap per repetition is not enough to estimate a gap-specific tail distribution;
use gap samples/max and repeated_gaps for additional evidence.

Requested storage includes object, borrowed slots/lateness, grouped arrival arrays, pending state,
retained workspace and output. Strict releases input metadata after construction. Explicit transient
sort records are 3 uint32_t per agent, released before grouped pending arrays are allocated.
Peak construction bytes include input and output buffers and the larger of the sort stage and
steady state; these are analytical requested bytes, not RSS, stack consumption or allocator overhead.
Exclude libc qsort internal scratch, benchmark instrumentation buffers and unused local objects.
No allocation-failure injection or heap-operation profiling is added here.

## Reproduction

```
python3 scripts/run_bt11p5_3c2b.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_3c2b.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_3c2b.py --cc gcc --cpu 0 --counts 1000 10000 100000 --warmup 30 --frames 120 --repeats 3
```

Default matrix: 486 runs (54 quick, 108 verify-only). `--distributions` and `--scenarios`
restrict the matrix; `--out` selects a fresh result directory. Preserve raw.csv, samples.csv,
summary.csv, metadata.json, effective-options.json, correctness/ and all logs.

## Acceptance

Require unchanged fingerprints, prior exact differential and large-population checks, matching
per-frame recovery digests/statistics including warmup, valid accounting, sanitizer success,
and complete timing and storage reports. Negative performance results are valid. Do not select
an optimized recovery implementation solely on average latency; examine gap and overload tails.
No production integration or algorithm refinement in this milestone.
