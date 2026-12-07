# BT8.6 — correctness and performance acceptance

Run from a BT8.5 checkout with BT7's `scripts/run_agents.py`, `run_alloc.py`,
`run_cancel.py`, initialized Unity/ubench vendors and all six BT8 increments applied.
Extract this archive into the repository root. It adds development files only.
The two new benchmarks are registered in the isolated candidate's CMake file by
 the runner; the checkout's CMake files are not modified.

```sh
python3 scripts/run_bt86.py --cpu 0 --cc gcc
python3 scripts/run_bt86.py --cpu 0 --cc clang
```

V0 = BT7.4d.2 V3; V1 = BT8.5. Reverse the six original BT8 patches in an
independent Git snapshot (documentation hunks excluded), validate exact changed
paths, check hashes of the six unchanged legacy benchmark sources. The allocation
benchmark differs only in shared-definition memory accounting. Save source,
compiler, binary and patch fingerprints, build logs, test logs, raw measurements,
and runtime/cancellation disassembly.

Default: four paired repetitions; alternate the two variants' order, rotate
workload order; Release `-O3 -DNDEBUG`, LTO off, pinned CPU. Release and Debug
ASan/UBSan tests must pass before measurement (12 baseline and 19 candidate
CTest targets per configuration on Linux GCC/Clang). `--skip-tests` is for smoke
runs only. `--build-only` builds/tests without measuring. A quick check:

```sh
python3 scripts/run_bt86.py --cpu 0 --cc gcc --groups runtime agents \
    --agent-count 100 --advanced-counts 100 --repeats 1
```

Legacy comparison: 24 runtime cases, all five agent workloads at 10,000 agents
(sequential/shuffled), all 29 allocation cases at 10,000 instances (tree builds
at 1,000), 30 cancellation cases at widths 16 and 4096. New candidate-only
measurements: 15 standard/decorator microbenchmarks and six advanced guard
population cases at 1,000/10,000/100,000 agents, sequential/shuffled. Override
`--groups`, `--widths`, `--alloc-count`, `--agent-count`, `--advanced-counts`,
`--repeats` or `--timeout` as needed. `--skip-new` runs the legacy comparison only.

The new microbenchmarks contain 4,096 root ticks per measured sample. Fixed
predicates, random samples and clocks isolate interpreter/provider overhead.
Running time cases intentionally use a stationary simulation clock. Random wait
and time timeout cycle cases alternate activation and completion/expiration and
report ns/root tick (multiply by two for a two-tick cycle). Evaluation timeout
expiration allows one running child tick, then aborts it. Blocked cooldowns are
primed before timing. Random chance uses a fixed successful sample, not an RNG
throughput benchmark. These are synthetic workload-specific costs.

The advanced population fixture duplicates the public-API tree and callbacks
from the advanced guard example but drives a periodic 128-step input schedule,
staggered agent phases and fixed random samples. It measures full sweeps, with
application context updates and status/lifecycle checks included. A shared
32-node tree uses independent instances; allocation, permutation generation and
warmup are outside the timed region. Context size includes diagnostics and is
not an estimate of production game agent memory. This workload has no BT7
counterpart and is not a paired comparison against the simpler BT7 guard.

Results: `summary.csv` / `summary.txt` (paired legacy comparisons) and
`summary-new.csv` (new absolute costs). Negative paired delta is faster.
Normalize using actual batch count/sweeps. Noise thresholds are unchanged: 5%
between-process and paired spread, 10% within-process spread, 2.5% ubench CI.
A complete single repetition is `SMOKE`. Material stable changes exceed 10%.
Neither `NOISY` nor `SMOKE` proves equivalence. `INCOMPLETE` and
`LAYOUT_MISMATCH` require investigation. A zero runner exit code establishes
successful collection, not absence of regressions. Reanalysis:

```sh
python3 scripts/run_bt86.py --analyze benchmark-results/bt86-...
```

Release gate: verify strict standalone build, all test gates, unchanged legacy
instance memory, expected shared-tree overhead, and no unexplained material
regression in existing or representative population workloads. New absolute
benchmarks become a reference only after acceptable repeated measurements.
GCC/Clang LTO, external consumer and other target platforms should be verified
separately; LTO is intentionally excluded from the timing matrix. Linux
allocation-failure wrapping tests are intentionally disabled under LTO. Do not
publish a release solely on the basis of these synthetic benchmarks. Existing
API/README documentation must reflect shallow owned parameters, explicit abort
clearing behavioral history, clock/provider contracts and the new standard
behaviors/decorators; see the individual BT8 documents. No version bump here.
