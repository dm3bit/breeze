# BT11P.1 — Population ceiling and profiling

This is an experimental Linux benchmark, not a production change. It checks the
accepted BT11.5 production fingerprints before compiling a Release library
(`-O3 -DNDEBUG`, tracing and LTO disabled). The executable uses a monotonic
clock around repeated population sweeps rather than ubench so optional PMU
measurements can cover the same region. Initialization, warmup, validation
outside the sweep and teardown are excluded from the reported elapsed time.

## Workloads

| Name | Timed operation |
| --- | --- |
| index | Sum a precomputed order array (not a literal empty loop) |
| inline_condition | Update phase and evaluate inline predicate |
| direct_condition | Same predicate through a separate translation unit |
| indirect_condition | Same predicate through a function pointer obtained externally |
| state_machine | Update phase and a counter, evaluate predicate inline; illustrative lower bound, not equivalent to the guard |
| condition | Same predicate as one Breeze condition, phase update and checked status |
| running | Single continuously running action, increment application counter |
| memory | Memory sequence of 64 true conditions and running action; steady-state continuation |
| reactive | Reactive selector containing a reactive sequence (phase predicate and running action) and fallback running action |
| advanced_inputs | Existing guard input update only, no interpreter or callback lifecycle |
| advanced | Existing named 32-node guard with same input-generation logic as BT11.6 |

All use identical order generation (fixed seeded Fisher–Yates shuffle or index
order); simple fixtures use an eight-byte context, advanced fixtures use the
existing guard context. Context sizes, state sizes and node counts are recorded.
The condition paths use matched sweeps and checksums. Checksums are accumulated
once per sweep to avoid a volatile write per agent. Breeze cases validate status
and callback state. Advanced guard verifies coverage after 256 warmup sweeps.
The smaller fixtures warm up for eight sweeps. The guard input-only fixture does
not produce the same application state as a real guard, and the state-machine
fixture is intentionally much simpler. Do not subtract these timings to claim
an exact interpreter overhead. A semantically equivalent specialized guard is
BT11P.2, not part of this package.

## Run

Extract into repository root after BT11.5. No vendors needed for this isolated
benchmark (the ordinary Unity/ubench suites remain unchanged).

```
python3 scripts/run_bt11p1.py --cpu 0 --cc gcc
python3 scripts/run_bt11p1.py --cpu 0 --cc clang
```

Default: 1k/10k/100k, two traversal orders, 11 workloads, four process-level
repetitions (264 timing processes), plus 14 separate counter processes at the
largest count. Randomized reproducible case order per repetition. Use `--large`
to include 1M agents (several hundred MB for advanced heap instances and
contexts, allocator overhead extra; significantly longer warmup). `--counts`
selects populations explicitly. `--quick --repeats 1` runs 22 timing and 14
counter processes at 1k; `--no-counters` skips PMU passes. `--analyze DIR`
regenerates raw, summary, counter and ratio CSV files from the manifest and logs.
The runner uses Linux taskset; pin the same physical core type for both compilers.
No affinity changes are made to the user's shell.

## Hardware counters

Separate runs open Linux perf_event_open counters for user-space cycles,
instructions, branches, branch misses, generic cache references/misses, L1D,
LLC and dTLB read misses. Enable after warmup, disable after timed sweeps.
Opening, reading and closing counters is outside elapsed timing, but the enable/
disable calls are sequential, so there is small boundary skew between events.
Counters are independently scheduled and may multiplex; report raw value,
enabled and running time, running fraction, and scaled count per agent. Missing
or inaccessible events are omitted and diagnostic messages remain in raw logs.
Do not interpret missing events as zero. Treat low running fractions cautiously;
compare counter ratios only when both events are credible, and prefer targeted
non-multiplexed follow-ups for strong conclusions. Hybrid CPUs may not expose
all generic events on every core. No elevated privileges are requested.
Counter runs are not included in ordinary timing statistics.

## Analysis

`summary.csv` gives median, min, max, relative range, frame milliseconds and
percentage of a 60 Hz frame for a full sweep. A range over 5% is labeled NOISY;
fewer than three process repetitions are SMOKE. STABLE is a descriptive label,
not a statistical confidence interval. `ratios.csv` reports paired ratios by
repetition (shuffled/sequential and selected workload contrasts). Contrasts are
not semantic equivalence or exact cost attribution. No performance acceptance
gate is imposed at this stage. `counters.csv` may have only its header if PMU
access is unavailable. Preserve the logs and metadata for diagnosis; build/
and the executable may be omitted from a result archive.

A 60 Hz frame is 16.667 ms. For 100k agents, a 2% budget requires 3.333 ns/agent
and a 1% budget requires 1.667 ns/agent. These are single-core full-sweep targets,
not equivalent to scheduled AI or parallel wall-clock time.

## Local verification

GCC 14.2 and Clang 17: strict C17 benchmark compilation with warnings as errors;
22 timing runs each at 1k (one repetition). GCC additionally completed 22 timing
runs at 100k and 14 counter attempts at 1k. The container exposes no usable
hardware PMU events (perf_event_open reports ENOENT); no counter values were
fabricated. All results are diagnostic smoke measurements. No production source
changes or new correctness acceptance matrix. Full repeated measurements and
hardware attribution remain pending on the user's system.
