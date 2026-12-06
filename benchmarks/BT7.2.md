# BT7.2 — Multi-agent throughput

This suite uses only the Breeze public API and the existing ubench dependency.
It does not change production code, the allocator, or existing microbenchmarks.
The Python runner requires Linux CPU affinity support and the standard library.

## Run

From the repository root, with the existing performance power profile and the
BT7.1f production patch applied:

```sh
python3 scripts/run_agents.py --cpu 0 --cc gcc
```

Default: five workloads, five population sizes (1, 100, 1000, 10000, 100000),
two traversal orders (only sequential at population 1), and three independent
repetitions. This is 45 cases / 135 measured runs per compiler. Each case has a
fresh process and fixture. Run Clang separately with `--cc clang` if desired.

A shorter smoke run (not acceptance data):

```sh
python3 scripts/run_agents.py --cpu 0 --cc gcc --counts 1000 100000 --repeats 1
```

Other selectors: `--workloads running memory reactive parallel guard`,
`--orders sequential shuffled`, `--counts 1 100 1000 10000 100000`,
`--build-only`. The timeout is 60 seconds per benchmark process; increase
with `--timeout 120` if a large case needs more time. Timeouts and rejected
measurements are recorded as incomplete, not silently retried or discarded.

Direct execution after building the target with `BREEZE_BUILD_BENCHMARKS=ON`:

```sh
./build/benchmark-release/benchmarks/bench_agents guard 10000 shuffled --output=guard.csv
```

## Workloads

| Workload | Shared tree | Measured execution |
|---|---|---|
| running | One running action | Stable continuation |
| memory | Memory sequence, 64 true conditions, one running action | Resume directly at the running child after warm-up |
| reactive | Reactive selector with guarded running action and fallback running action | Change visibility every 16 ticks, staggered across agents |
| parallel | ALL, eight running actions | Visit eight active children |
| guard | 12-node BT6-style reactive combat/patrol tree | Retry pathfinding, move, repeat shots, concurrent tracking, and preemption |

The guard is a reduced, non-logging synthetic simulation, not BT6's exact
application callbacks or actual navigation, physics or animation. Visibility
cycles over 32 sweeps, with an initial phase offset `agent_index % 32`.
Tracking takes 10 ticks so a second combat activation can be interrupted when
visibility is lost. A warm-up check requires every guard to have fired and
experienced a tracking abort. All timed ticks check runtime errors and legal
root statuses. The two dynamic workloads include updating visibility phase in
the timed path; comparisons with static workloads therefore include application
work as well as interpreter overhead.

All instances are separately allocated in index order and share one immutable
tree per case. Contexts and index/pointer tables are arrays. Sequential traversal
uses the allocation order, not a guarantee of physically contiguous allocations.
Shuffled traversal uses a fixed deterministic Fisher-Yates-style permutation
(xorshift32 seed 0x9e3779b9, modulo selection), built outside timing and reused
for every sweep. Both orders visit each instance exactly once per sweep and use
the same index indirection. This measures locality sensitivity, not fresh random
scheduling, not multi-threading, and not a mixed population of different tree
archetypes. The latter could be measured later if integration warrants it.

## Timing

Construction, allocation, permutation generation, 64 warm-up sweeps, validation
of warm-up effects, and cleanup are outside timed samples. A sample contains
`ceil(4096 / population)` full sweeps (at least one). For changing workloads
with more than one sweep, this is rounded up to a multiple of 32 to avoid
phase bias for small populations. Each sweep evaluates all agents once.
At large populations, one sweep per sample is sufficient; phase offsets spread
decisions over the population.

The fixture metadata printed by the executable supplies the exact divisor.
The analyzer never assumes that every sample contains 4096 ticks.

- `ns_per_agent = batch_mean_ns / (population * sweeps)`
- `sweep_ms = ns_per_agent * population / 1e6`
- `agents_per_second = 1e9 / ns_per_agent`

Sweep time is normalized from the measured batch (directly a single sweep
when sweeps = 1). It includes benchmark loop/index overhead, status checks,
volatile status sink and, for reactive/guard, the phase update. It does not
include a full game update. The one-agent reference is specific to this suite,
not necessarily identical to the prior leaf microbenchmarks.

The runner pins itself and child processes to the requested CPU; it does not
modify power settings. It builds a fresh Release target with strict C17,
`-O3 -DNDEBUG`, LTO and sanitizers off; CMake's first-party warnings remain.
Rounds rotate group order and alternate traversal-order pairs. This reduces
order bias without claiming to eliminate thermal or frequency effects.

## Analysis and output

Results are stored in `benchmark-results/bt72-<timestamp>/` with raw per-run
CSV, console log, exit code, build log, compiler commands, metadata, source and
executable hashes, order manifest, and `summary.csv` / `summary.txt`.
The `build/` directory may be omitted when sharing results.

```sh
python3 scripts/run_agents.py --analyze benchmark-results/bt72-<timestamp>
```

The summary reports medians and `(max-min)/median` between-run spread. A result
must have ubench confidence <= 2.5% and exit code zero to be accepted.
All requested repetitions must be present. Spread > 5% is marked `NOISY`;
fewer than three complete repetitions are `SMOKE`, and missing or inconsistent
results are `INCOMPLETE`. Ratios against the one-agent baseline and shuffled
vs sequential ratios are computed from medians only when both cases are `OK`.
These are investigation thresholds, not statistical significance tests.

`state_bytes` is Breeze's reported execution-state region including internal
padding; `context_bytes` is the benchmark's agent structure; `harness_bytes`
is the combined size of one instance pointer and one order index. Totals are
requested storage counts, not RSS or actual allocator footprints. They exclude
instance headers, header-to-state padding, allocator metadata and shared tree
storage. Full allocation/memory accounting belongs to BT7.3.
