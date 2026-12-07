# BT11P.5.3b.2 — Heterogeneous runtime workloads

Experimental only. Preserve the production runtime, accepted scheduler, phase assignment, weighted assignment and guard model. The new benchmark derives from `bench_population_5_3.c`. It uses the existing generic Breeze runtime, contiguous caller-owned instances, absolute synthetic time and existing input sampling.

## Work model

A reactive sequence contains an always-successful condition and the unchanged guard selector subtree. The condition executes once per due evaluation; it updates a private unsigned 64-bit recurrence, plus call and iteration counters. The original guard context is the first member of the extended context. The recurrence and counters are consumed after the timed loop, not through a volatile access or a per-agent clock. Work classes and patterns match BT11P.5.3b.1: 1/2/4/8, varied, phase-correlated (every 30th agent weight 8), clustered (first quarter weight 8). Control/moderate/heavy perform 0/16/64 iterations times weight per evaluation. The labels describe experimental parameters, not calibrated nanosecond targets or real game workloads. The wrapper adds nodes and context fields even in control mode. The original unmodified guard benchmark is retained as a separate baseline for the two unweighted phase policies, in `original.csv`.

## Measurement and verification

- Timed interval: due collection, weighted-due accumulation, input sampling, generic tick, lifecycle checks and status hashing. Phase assignment and final verification are outside this interval. No skipped frames in this milestone.
- Use full 30-frame cycles; frequency and total estimated work must be identical across phase policies. A Python fixture independently computes expected total counts and weighted work from the population. Per-frame measured counts/weights must match the histogram. Histograms and phase hashes must match across modes, repeats and intensities.
- Each agent's callback count and number of iterations (including warmup) must match its exact expected tick count derived from its phase and period. Canonical work digest, guard status, application and destruction digests match across scheduling variants; ordered traversal must also match the sequence digest. Guard digests must match across intensities with identical assignments. Original unwrapped guard results are checked against wrapped zero-work results for ordinal and load-aware policies. Different phase policies legitimately observe different inputs, so guard digests need not match between them.
- Reference scan is used in quick and sanitizer matrices; acceptance compares ordered and direct with the accepted differential scheduler suite run first. Direct execution is valid here because the workload is agent-local; this is not a guarantee for arbitrary shared-state callbacks.
- `calibration.csv`: full-frequency total evaluation cost for each uniform weight class at every intensity, with identical guard workload and phase. This is not an isolated kernel timing. Calibration uses 10k agents (1k in quick mode), 30 measured frames and the requested warmup. Use repeated calibration data to assess fixed-cost effects and the approximate cost model; raw weights are never silently converted into measured costs.
- `raw.csv`, `samples.csv`, `cycle.csv`, `summary.csv`: preserve measured durations, due counts, estimated loads, mean/P50/P95/P99/max, weighted/count distribution, Pearson weight-latency correlation (undefined if either series is constant), phase assignment latency, same-traversal speedups against ordinal. `summary.csv` aggregates medians of per-run metrics. `original.csv` includes separate original-guard measurements. Individual logs, compiler flags, fingerprints and effective options are retained.

## Reproduction

```
python3 scripts/run_bt11p5_3b2.py --cc gcc --cpu 0 --quick
python3 scripts/run_bt11p5_3b2.py --cc gcc --verify-only --sanitizers
powerprofilesctl set performance
python3 scripts/run_bt11p5_3b2.py --cc gcc --cpu 0 --counts 10000 100000 --warmup 30 --frames 120 --repeats 3
```

Quick: 36 main + 12 calibration + 6 original runs. Sanitizers: 324 main + 54 original runs (1/19/257 agents, mixed/full/low, three intensities, phase-correlated pattern, reference/ordered/direct). Acceptance: moderate all three patterns, heavy and control phase-correlated only; 480 main + 36 calibration + 48 original runs. Optional filters `--patterns`, `--intensities`, `--distributions`, `--counts`, `--no-calibration`, `--out`; quick and verify-only override the main workload matrix. Control/heavy require phase-correlated. Quick and verify-only use 30 measured frames. For shorter performance smoke, use `--counts 10000 100000 --frames 30 --repeats 1 --patterns phase_correlated`.

## Acceptance

All correctness and sanitizer checks must pass. Compare mean and tail latency (especially maximum; 30-frame periodic spikes can evade P95), weighted balance, count variability, and calibration across policies and traversal modes. Report regressions. No mandatory speedup; retain ordinal as default unless target hardware evidence warrants a change. Weighted locality is constrained by regular phase spacing; neither weighted policy is globally optimal. No hardware counters, true gameplay cost model, cost-adaptive assignment, parallelism or production integration are evaluated here. Actual runtime memory footprint changes from BT11P.5.3a because of the wrapper and instrumentation, and the benchmark retains slots for exact per-agent validation; do not compare absolute times against prior milestones as if these were identical workloads. Pearson correlation does not establish causality. The original guard baseline is executed separately after the main matrix, so its timings are contextual rather than strictly interleaved.

Local verification: GCC and Clang quick, GCC ASan/UBSan with leak detection, 48 shortened large-population phase-correlated runs and 32 shortened 10k varied/clustered runs on final implementation. CMake target builds. Full 480-run acceptance and complete production CTest suite were not run locally. Target hardware acceptance is pending.
