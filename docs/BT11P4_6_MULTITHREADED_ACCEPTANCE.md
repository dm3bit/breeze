# BT11P.4.6 — Multithreaded acceptance

This benchmark freezes the BT11P.4.4 participating-coordinator dynamic scheduler
and V6b state layout. It introduces no production runtime changes. V9a remains
an archived alternative. Linux CPU affinity and 64-byte allocation alignment are
benchmark policies, not production Breeze requirements.

## Controlled comparison

Both executors share the identical 32-node guard tree, narrow 120-byte application
context, input progression, callback semantics, warm-up and measurement lengths.
Both use caller-owned contiguous aligned instance storage. The generic executable
calls the production `breeze_tick` and uses `breeze_instance_init` and
`breeze_instance_destroy`; it queries the production storage size and alignment
and rounds the slot stride to that alignment. The V6b executable uses the
existing specialized executor and external storage interface. The generic build
still links the experimental tree-construction helpers, but never dispatches the
specialized tick path. No LTO. Trace disabled. This compares the optimized generic
storage configuration with the specialized one, not the historical heap-per-agent
baseline. The specialized executor is fixed-topology and not an automatic
optimization of arbitrary production trees.

Default variants: generic serial; generic parallel with max(`--workers`); V6b
serial; V6b parallel with each specified worker count. All parallel runs use the
same unmodified dynamic block pool with coordinator participation, no prefetch or
worker profiling. Participants use the prefix of `--cpus`, including the caller on
the first CPU. Default block size 1024 (multiple of eight required to align block
boundaries on the tested ABI), sizes 1k/10k/50k/100k, workers 4/6, both phase
assignments, three repetitions. CPU numbers are explicit inputs, not detected
performance classes. Adjust them for other machines. The runner records actual
storage sizes, affinity, topology, options, compiler and source fingerprints.

## Run

From the current repository (BT11P.4.5 installed):

```sh
python3 scripts/run_bt11p4_6.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --quick --repeats 1
python3 scripts/run_bt11p4_6.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6
```

The example CPU IDs are the six distinct P-cores on Dmitriy's measured machine.
On another host choose appropriate allowed IDs. For a smaller experiment add
`--counts 10000 100000` (halves the default performance matrix, but does not
characterize the full crossover). A different participant list can be passed
with `--workers`; generic parallel always uses the maximum. The default matrix
has 40 configurations, three repetitions and two independent measurement modes
(120 throughput processes and 120 latency processes). Quick has 10
configurations, 32 measured sweeps per process; it is a correctness/report smoke
test, not an acceptance measurement.

```sh
python3 scripts/run_bt11p4_6.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --sanitizers --verify-only
python3 scripts/run_bt11p4_6.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --tsan --verify-only
```

Each command builds a fresh production library in a distinct output directory.
The release verification additionally links a separate allocation-guard build
with GNU `--wrap` for `malloc`, `calloc`, `realloc`, `aligned_alloc`, and `free`.
The guard is armed during warm-up and all measured updates; an intercepted call
aborts. This covers direct calls from linked C objects, not allocation calls
inside dynamically linked libc/pthread internals or arbitrary external callbacks.
Do not interpret this as a global allocator audit. Allocation-guard binaries do
not contribute timing samples. Instrumented binaries never produce acceptance
performance reports. TSan support may depend on the host OS/toolchain.

## Correctness

The unchanged pool checker covers exact-once dispatch for static/weighted/dynamic
policies, both coordinator modes and partial thread-creation cleanup. Existing
compact external-storage and generic differential checks must pass; the reference
transcript is `eda41eb3c1c2b1db`. New differential checkers independently run generic
and compact execution in the parallel side and the other implementation in the
serial reference, comparing per-agent result/error, application state, meaningful
execution state and periodic reset behavior, including invalid clocks. Both
exercise caller-owned generic storage. Each checks 257 agents over 1,024 sweeps.
Boundary runs exercise 1, 257 and block+1 agents, both executors, both phase
assignments, serial/max-worker parallel, and both measurement modes. For every
matched population, phase, warm-up and sweep count, root-status, application and
post-destruction digests must match. This validates the synthetic independent-agent
workload; arbitrary callbacks with shared mutable state still require application
synchronization. Bounded 16-bit diagnostic counters permit at most 65,000 measured
sweeps plus 256 warm-up and final cancellation.

## Measurement protocol

All initialization, memory allocation, tree and worker creation, warm-up (256
sweeps), and finalization are outside the timed interval. Each sweep includes
input updates, tick execution, dispatch, synchronization and result reduction.
The scripted application clock advances 0.25 simulation seconds per sweep; updates
are back-to-back, not paced at 60 Hz. These are update-latency samples, not whole
real-game frame times. No per-agent measurement instrumentation.

* Throughput: one monotonic wall-clock interval and aggregate process CPU clock
  around the full measured loop (`--sweeps`, default 512).
* Latency: a separate fresh process with the same workload and per-update monotonic
  clock sampling (`--latency-sweeps`, default 512). Preallocated sample storage;
  sample formatting and output occur after timing. No clock-cost subtraction.
  Do not combine these timing estimates with the uninstrumented throughput results.

Configuration order is deterministically shuffled within each repetition;
throughput/latency order alternates between repetitions. This is not a completely
counterbalanced design. For default sweeps, each configuration's latency
histogram contains 1,536 samples pooled from three runs. P50/P95/P99 are nearest-rank
percentiles, stddev is population standard deviation, and maximum is the largest
observed sample, not a guaranteed worst case. Deadline misses count samples
strictly exceeding 2% of a 60 Hz frame (333,333.33 ns). Pacing, real engine load,
thermal state and other systems are not controlled by the runner.

## Reports

- `raw.csv`: independent throughput and latency-process records including CPU
  consumption, storage, timing, and checksums; `measurement` distinguishes modes.
- `summary.csv`: uninstrumented throughput only. Paired speedups versus generic
  serial and each executor's own serial; matched generic same-participant speedup
  where available; CPU-time ratio versus own serial. The generic parallel reference
  exists only at the maximum participant count. Median of paired repetition
  ratios, not a ratio of absolute medians. Spread is range divided by median;
  5% is an exploratory noise flag, not a statistical confidence bound. Serial
  self-comparisons are labeled REFERENCE, not STABLE.
- `frames.csv`: one row per measured update, excludes correctness/boundary cases.
- `latency_runs.csv`: distribution per run; `latency_summary.csv`: pooled
  distributions, including deadline-miss counts/rates. Review per-run differences
  before interpreting pooled quantiles. Observations within a run are correlated.
- `metadata.json`, `*-check.log`, `verify-*.log`, `verify-latency-*.log`,
  `alloc-*.log`, `timing-*.log`, and `latency-*.log`: reproducibility and evidence.

## Acceptance decision

No further layout or scheduler tuning unless the results expose a concrete
regression. Verify correctness and zero direct allocator calls first; then assess
serial/parallel crossover and generic vs specialized gains. Prefer the smallest
participant budget that meets workload deadlines with acceptable CPU overhead.
The target of 167–333 us for 100,000 agents is a wall-clock target for this
benchmark, not a guarantee for production generic Breeze or arbitrary hardware.
Average and tail latency must be assessed separately. A fast median with poor P99
is not real-time acceptance. GCC is the intermediate compiler; cross-architecture,
Clang and trace-enabled parallel coverage remain final portability work.
