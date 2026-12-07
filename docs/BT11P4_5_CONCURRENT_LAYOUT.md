# BT11P.4.5 — Concurrent layout evaluation

This benchmark compares V6b (192-byte contiguous instance) and V9a
(152-byte primary instance and 48-byte separately allocated timeout state).
Both use the narrow 120-byte context, unchanged BT11P.4.4 dynamic scheduler,
participating coordinator, 64-byte aligned allocations, no explicit prefetch,
and separate executable builds. The 64-byte alignment and layout sizes are
experimental ABI assumptions, not production requirements. No production files
are changed. No CPU topology is hard-coded in the runner.

## Run

Extract into the repository containing the accepted BT11P.4.4 and BT11P.3f
increments. GCC/Linux only for intermediate measurements. CPU lists below are
specific to the development laptop; use an appropriate distinct list elsewhere.

```sh
python3 scripts/run_bt11p4_5.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --blocks 1024 --quick --repeats 1
python3 scripts/run_bt11p4_5.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --blocks 1024 --counts 100000 --sweeps 512 --repeats 3
python3 scripts/run_bt11p4_5.py --cc gcc --cpus 0 1 3 6 8 10 12 13 14 15 16 17 18 19 --workers 14 --blocks 512 --counts 100000 --sweeps 512 --repeats 3
```

36 parallel timings plus 24 serial timings across both full experiments.
Serial references are aligned, layout-specific, and run on the first CPU.
Configuration pairs are shuffled deterministically, layout order alternates
by repetition. Worker counts include the participating coordinator. The block
size must be a positive multiple of eight, ensuring both layouts' primary and
secondary regions and context have aligned full-block boundaries for 64-byte
cache lines. The last partial block is bounded by the pool implementation.
V9a allocates and initializes a separate cold array before warm-up and frees it
only after workers have joined and every instance has been finalized.

## Verification

The runner checks source fingerprints, existing pool coverage, both layout
specific differential and storage checkers, and a parallel per-agent checker
for both layouts. It compares all three population checksums across layouts,
serial/parallel modes and workers for each count/phase/sweep count, verifies
actual sizes and base alignment, and checks boundary populations before timing.
Use `--sanitizers --verify-only` or `--tsan --verify-only` separately for a fresh
instrumented build. No timing data from instrumented binaries is accepted.
The benchmark's uint16_t counter bound remains 256 warm-up + at most 65000
measured sweeps + final cancellation.

## Reports and decision

`raw.csv` contains layout, worker count, phase, timing, process CPU time,
requested per-agent sizes and semantic checksums. `summary.csv` contains median
update latency, median CPU ns/agent, matched speedup against the layout-specific
serial reference, paired V9a/V6b latency and CPU-time ratios, spread and frame
budget. `metadata.json` records fingerprints, compiler, arguments and topology.
A ratio below one favors V9a. Do not interpret self-comparisons as proof of
stable absolute timings. Timing is mean per sweep, not a tail latency measure.
Requested storage excludes allocator overhead, alignment rounding and pool/tree
bookkeeping. No hardware counters are collected: memory contention explanations
remain hypotheses. The 512-agent and 1024-agent results are separate experiments,
not matched topology comparisons. Keep V6b unless V9a shows repeatable practical
benefit (roughly 10% latency or CPU-time improvement without important tradeoffs).
Do not extrapolate the selected layout to every CPU or behavior tree.
