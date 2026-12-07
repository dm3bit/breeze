# BT11P.5.2c — Generic runtime integration

Experiment only. The production runtime and both accepted schedulers are unchanged.
`bench_population_5_2.c` derives from the frozen BT11P.5.1 workload: same guard tree,
caller-owned contiguous instances, layout-2 contexts, initialization, sampling,
absolute synthetic time (0.25 s per frame), lifecycle checks and destruction.

## Variants and methodology

- `full`: linear evaluation of every agent on each call, without scheduler.
- `reference`: BT11P.5.1 scan.
- `grouped_ordered`: BT52_ORDERED_SMALL (accepted BT11P.5.2b.1 implementation).
- `grouped_direct`: BT52_DIRECT (bucket order).

Distributions and frame jumps match BT11P.5.2b.1. The full control ignores the
frequency assignments, but uses the same simulation frame progression. It is
repeated for each distribution to provide matched controls. Warmup progresses
real scheduler and agent state; measured counts and timings exclude warmup.
The timer includes collection, input sampling, ticks, lifecycle checks and
status hashing. It excludes construction, destruction, final application
checksums and per-frame digest aggregation. It does not isolate cache misses or
pure tick cost. Do not subtract independently measured scheduler-only times.

The reference is the comparison for scheduled variants. A commutative sum of
mixed (agent index, status) pairs per frame, folded with frame/count into a
history digest, allows direct traversal comparison without requiring identical
order. An additional ordered digest must match for ordered traversal. Both
include warmup. Final application and destruction checksums use the original
canonical agent-index order. All variants perform the same digest computations.
These are checksum-based integration checks, not collision-free state proofs;
the independent exact scheduler differential suite runs before the benchmark.
Callbacks in this fixture are agent-local; direct order is not generally
semantically equivalent for shared-state application callbacks.

The new per-frame timer, warmup and status digest work mean these timings are
not directly interchangeable with BT11P.5.1. No allocation instrumentation or
hardware counters are added. P99 estimates with 120 samples are coarse.

## Reproduction

```sh
python3 scripts/run_bt11p5_2c.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_2c.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_2c.py --cc gcc --cpu 0 --counts 1000 10000 100000 --warmup 30 --frames 120 --repeats 3
```

Quick: 24 runs. Sanitizer verification: 48 runs (19 and 257 agents). Full:
216 runs. The runner uses a fresh generic CMake library build with trace/LTO
 disabled, retains existing scheduler fingerprints and records raw and per-frame
CSV, summary, compiler/build logs, hardware metadata and effective options.

Acceptance: exact scheduler checks and all applicable integration digests match;
full coverage is verified for every full control; sanitizer checks pass. Compare
matched complete frame latency, tails and evaluation fractions before choosing
an execution policy. No mandatory speedup threshold; negative results are useful.
