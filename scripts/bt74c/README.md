# BT7.4c — Shared stateful-node index comparison

Run from the repository after applying BT7.4b. Requires Linux, Python 3, CMake,
Git, GCC or Clang and the existing Unity and ubench submodules. The existing
`run_alloc.py`, `run_cancel.py` and `run_agents.py` are imported unchanged.

```
python3 scripts/run_index_comparison.py --cpu 0 --cc gcc
python3 scripts/run_index_comparison.py --cpu 0 --cc clang
```

The runner copies the current sources, build definitions, tests, examples and
vendors into the result directory as V1. It reverses the bundled, original
BT7.4b patch in a separate V0 copy, validates the seven-file difference set,
and records SHA-256 fingerprints of both snapshots. The only benchmark source
change is the original BT7.4b shared-index allocation accounting in
`bench_alloc.c`; timed benchmark operations are unchanged. The V0 test suite
excludes the index-specific tests. This is a paired experiment against the
current repository minus BT7.4b, not a checkout of a historical commit.

Each variant must pass its Release and ASan/UBSan CTest suites (11 targets for
V0, 12 for V1). Builds use Release, -O3 -DNDEBUG, C17, LTO disabled, identical
CPU affinity and compiler. The test gates run before the measured matrix.
`--skip-tests` is for diagnostics only and results are labeled SMOKE even if
three or more repetitions are requested. Unity is required for acceptance.

## Default matrix

* Cancellation: all 5 workloads, 3 modes, 4 widths. Batch size is four times
  BT7.4a's adaptive count, capped at 16384 (16: 16384; 128: 16384; 1024: 4096;
  4096: 1024). Same batch size for V0 and V1. `--cancel-multiplier 1` restores
  BT7.4a counts. Larger batches reduce timer overhead but do not guarantee
  stable results or identical cache behavior to BT7.4a.
* Allocation: all 29 eligible operation/workload combinations at one population
  size, default 10000, with tree construction at 1000; payload capped at 10000.
* Runtime: the unchanged 4 ubench suites, 24 benchmark rows, normalized by 4096.
* Agents: running, reactive and guard, sequential and shuffled, at 10000 agents.

99 process pairs per round, 594 measured process executions per compiler at
three repetitions, 119 aggregated comparison rows. Each pair runs adjacently;
variant order alternates by case and round. Fixture warmup and seven phased
samples are the existing benchmark implementation. Runtime/agent measurements
use the original ubench harness. No additional warmup process is introduced.

## Analysis

`summary.csv` contains the median of each variant's process measurements,
median paired V1/V0 ratio as a percentage change, speedup, variability and
layout metadata. Negative delta means faster. Timing comparisons are flagged
NOISY for >5% between-process or paired-ratio spread, >10% worst within-process
spread, or >2.5% ubench confidence (the existing agents parser rejects those
agent measurements outright). Stable changes beyond ±10% are marked
IMPROVEMENT or REGRESSION. These are investigation heuristics, not formal tests
of statistical significance. Footprint rows instead report medians and RSS
ranges, plus shared-definition requested-size changes. Instance/fixture layout
changes are errors; shared definition size is allowed to differ.

Raw CSV/log/exit files, order, manifest, test logs, compiler commands, source
and binary fingerprints and optional objdump/nm output are preserved. The
runner returns nonzero on incomplete or incompatible results or failed gates;
regressions and noisy cases require human review and do not cause failure.

Useful invocations:

```
# Short diagnostic, not acceptance
python3 scripts/run_index_comparison.py --cpu 0 --cc gcc \
  --groups cancel alloc --widths 16 4096 --repeats 1
# Original batch sizes and a focused matrix
python3 scripts/run_index_comparison.py --cpu 0 --cc gcc \
  --groups cancel --widths 16 4096 --cancel-multiplier 1
# Larger allocation populations (payload remains capped)
python3 scripts/run_index_comparison.py --cpu 0 --cc gcc \
  --groups alloc --alloc-count 100000
# Reanalyze without running benchmarks
python3 scripts/run_index_comparison.py --analyze benchmark-results/bt74c-...
```

Preserve the complete result directory for reproducibility; for sharing, the
`build/` and `sources/` directories can be omitted because fingerprints and
compiler commands are recorded. No production files are modified by the runner.

Acceptance priorities: major sparse lifecycle gains, no reproducible >10% dense
or ordinary tick regression, unchanged requested per-instance memory and
correctness gates passing. In mixed trees a dense target subtree may still use
the explicit index path; dense preemption deserves particular attention.
