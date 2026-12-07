# BT11I.7 — Combined production acceptance

This is an acceptance milestone, not a new optimization. The production
library and public API are unchanged from BT11I.6. Performance acceptance
on the target machine is pending; local verification is complete.

## Workloads and execution

The Linux runner builds the current production library, all unit tests and
examples. It uses the compact GuardAI context (BT11P3C_LAYOUT=2) and the
same synthetic input sampling as BT11I.4/6 (simulation time advances 0.25 s
per scheduler frame; this is not a simulation of wall-clock 60 Hz).

The default matrix is 100,000 resident agents, 30 warmup and 120 measured
frames, three repetitions, alternating serial/parallel order, 256-slot
blocks and user-selected pinned CPUs. Seven workloads times two modes times
three repetitions yield 42 runs. Both modes use production batch APIs.

| Workload | Selection and updates |
| --- | --- |
| full | All slots, dense range, no scheduler |
| static | Balanced mixed frequencies, static ordered collector |
| dynamic | Same schedule, dynamic periodic collector |
| sleep50 | Dynamic wake, 50% initially asleep, explicit requests |
| sleep90 | Dynamic wake, 90% initially asleep, explicit requests |
| sleep100 | All asleep, explicit requests only |
| changing | Initially 50% asleep; frequency, phase and awake changes, requests and skipped frames |

Mixed periods 1/2/6/30 use 5/15/30/50% of slots. Sleep assignment at the
default population preserves the frequency mix. Wake workloads submit 100
request targets twice each per collection. Changing workload submits 1,000
explicit frequency/phase changes and 100 awake-state changes per collection
(request counts include no-ops), advances seven frames every eleventh step,
and submits the same wake requests. Small verification populations use at
least one request/change, and a different initial awake distribution to
exercise both awake and sleeping slots. No arbitrary application events,
entity lookup, AI LOD discovery, physics, rendering or other engine costs
are included.

The unchanged BT11P.4.4 pool is used as an external executor. Because the
pool's original range size is fixed, it dispatches one callback per
participant; a benchmark-local atomic counter distributes blocks of the
current due list. There is no population-sized empty-job scan. The caller
participates. All nonempty parallel selections are dispatched, even if only
one block is needed; no automatic serial/parallel threshold is introduced.
The scheduler runs on the coordinator and all jobs finish before the next
collection. No ordered global callback guarantee in parallel mode.

## Verification

The default runner compares per-frame due counts, ordered selection and
status digests, final application and destruction digests, and production
memory accounting across all repetitions and execution modes. It also
requires static/dynamic periodic workloads to have identical semantic
traces. Different workloads legitimately change the behavior history and
are not required to have matching digests. Each collection is checked for
unique ascending indices and each result for execution/lifecycle errors.

`--verify-only` runs 257 slots, 5 warmup + 24 measured frames, one repetition,
blocks of at most seven slots, and three topologies: canonical GuardAI,
a parallel-any tree combining patrol and retreat, and a memory sequence
with a timed wait. All seven workloads and both modes are checked (42 short
runs). An independent per-slot scan validates selections before execution.
Verification timings include the oracle and must not be used as performance
results. `--sanitizers` adds ASan/UBSan and tracing to this mode. These checks
are not a ThreadSanitizer test or a proof of race freedom for application
callbacks. Production callbacks in this benchmark have independent context.

## Metrics and exclusions

* `total_ns`: scheduler mutations, explicit requests, collection, synthetic
  input sampling, batch evaluation/result writes, external dispatch and join.
* `schedule_ns`: mutation, request and collection portion (timer overhead
  only in full workload).
* `cpu_ns`: process CPU clock delta over the same work, summed over all
  threads, including coordination; not a percentage of one wall frame.
  Clock sampling overhead is included. Validation hashes, logging, creation
  and destruction are outside the timed interval. Reported speedups compare
  elapsed latency, not aggregate CPU use.
* `steady_bytes`: requested population/context bytes, shared finalized tree,
  retained scheduler bytes and full selection/result buffers (no selection
  buffer for dense workload). Tree and scheduler requested allocation peaks
  are tracked separately; scheduler peak includes temporary balance storage.
  Setup slot array costs count*sizeof(breeze_schedule_slot_t) separately.
  These figures exclude allocator metadata, OS stacks, external executor
  bookkeeping, tiny benchmark descriptors and verification-only arrays;
  they are not peak RSS or whole-engine memory. Allocation counters require
  no tree/scheduler allocator calls during frame processing and zero live
  bytes after destruction.
* `summary.csv`: medians of per-run means and nearest-rank percentiles;
  `worst_total_ns` is maximum across all runs. `raw.csv` contains per-run
  stats and final digests. `samples.csv` includes warmup and measured frames.
  `metadata.json` records effective settings and source hashes, with CTest
  and compile logs alongside.

## Local results (not controlled target hardware)

The exact BT11I.6 production sources/public headers match all 27 recorded
fingerprints from the accepted hardware archive. GCC Release and Clang
Debug/trace/ASan/UBSan pass the complete 40-target suite and 42 short runs
each. The default GCC matrix passes all 42 runs, 5,040 measured frames and
123,137,256 measured evaluations. Static/dynamic traces and all paired
serial/parallel digests match. No production changes were needed.

Local median means and P99s (microseconds) from the final full matrix:

| Workload | Serial mean | Parallel mean | Serial P99 | Parallel P99 |
| --- | ---: | ---: | ---: | ---: |
| full | 6072.66 | 2534.81 | 8163.87 | 3762.93 |
| static | 2277.13 | 983.93 | 3583.76 | 2458.23 |
| dynamic | 2305.35 | 993.43 | 3400.87 | 1715.09 |
| sleep50 | 1197.35 | 560.75 | 1890.91 | 1043.47 |
| sleep90 | 228.11 | 201.51 | 815.78 | 586.79 |
| sleep100 | 17.68 | 80.86 | 62.24 | 383.24 |
| changing | 2114.44 | 969.77 | 4061.31 | 1705.08 |

Container timing is noisy, so the target machine determines final
acceptance. The local results do not establish a general 167–333 us
frame-budget guarantee; in particular 90% sleeping meets the upper bound
on mean latency but not P99. Parallel overhead outweighs benefit for 100
requests. This is expected to be an application-side dispatch decision,
not a reason to introduce another automatic policy.

## Reproduce

```sh
python3 scripts/run_bt11i7.py --cc clang --cpus 0,2,4,6 --verify-only --sanitizers
python3 scripts/run_bt11i7.py --cc gcc --cpus 0,2,4,6
```

Use actual available CPU IDs, preferably separate physical cores. No Git
baseline worktree is required. The only dependencies beyond the existing
production build are the historical pool and GuardAI model already present
in benchmarks. Archive the result directories, excluding the build tree and
benchmark binary. No new optimizations should be added before acceptance.

## Final decision criteria

Correctness and lifecycle equivalence are mandatory. Report actual mean,
P95/P99 and worst observed latency and aggregate CPU cost for each workload.
Compare the 167–333 us wall-time objective separately for each scenario,
not across unlike schedules. Record memory and dispatch trade-offs, with
no extrapolation from a single tree to arbitrary application workloads.
If results confirm the selected mechanisms, close BT11I and proceed to
BT12 advanced selectors. A performance target missed in a fully active
population is a documented limitation, not itself a semantic failure.
