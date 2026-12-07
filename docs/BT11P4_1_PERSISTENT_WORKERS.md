# BT11P.4.1 — Persistent workers

Experimental Linux/GCC-only benchmark. No production library changes. Requires
previous BT11P.3f dependencies and their fingerprinted sources. V6b: 192-byte
instance plus 120-byte context, separate contiguous arrays, no prefetching.

## Run

Inspect topology (`lscpu -e=CPU,CORE,SOCKET,ONLINE,MAXMHZ` and
`cat /sys/devices/system/cpu/cpu*/topology/thread_siblings_list`). Choose distinct
allowed logical CPUs; the order determines the worker-count prefix. Example
CPU IDs below are illustrative, not a verified physical-core mapping.

```
python3 scripts/run_bt11p4_1.py --cc gcc --cpus 0 1 2 3 --quick --repeats 1
python3 scripts/run_bt11p4_1.py --cc gcc --cpus 0 1 2 3
python3 scripts/run_bt11p4_1.py --cc gcc --cpus 0 1 2 3 --sanitizers --verify-only
python3 scripts/run_bt11p4_1.py --cc gcc --cpus 0 1 2 3 --tsan --verify-only
```

Default: 1k, 10k, 100k; two phase assignments; serial and pool 1/2/4; three
repetitions (72 timings). `--counts`, `--workers` and `--repeats` override.
Run separate sanitizer invocations; never time instrumented executables.
Use a new `--out` directory if specified. CPU IDs must be allowed by the
process affinity. The coordinator and serial path are pinned to the first CPU,
and worker 0 shares this CPU with the coordinator. Every worker is pinned to
its corresponding CPU. Physical-core/SMT/E-core comparisons are deferred.

## Contract

The single coordinator creates persistent pthreads, partitions [0,count) with
quotient/remainder, then synchronously dispatches one generation per sweep.
Each worker accesses only its range. Empty ranges are supported. Mutex protects
all dispatch/completion state; predicate loops tolerate spurious wakeups. The
callback runs outside the mutex. Results are reduced only after all workers
finish. Destruction sets stopping, wakes and joins every created worker before
freeing state. Partial startup failure joins already created workers. Callback
must not recursively dispatch, destroy the pool or mutate other workers' data.
No concurrent calls to pool API. Shared tree is immutable and remains live until
workers have stopped and all instances have been finalized.

The benchmark uses the original bounded uint16 diagnostics (256 warmup + at
most 65000 timed sweeps + final cancellation <=65257 increments per counter).
No allocations in dispatch or visit. Thread creation and population setup are
outside timing. Warmup uses the same dispatch path. One barrier per sweep.
`CLOCK_MONOTONIC` measures elapsed wall time; `CLOCK_PROCESS_CPUTIME_ID` measures
aggregate process CPU time (including coordinator, worker synchronization and
OS scheduling work). Reports contain mean latency within each run and median
across runs, not per-frame p95/p99. Effective CPUs = CPU time / wall time;
parallel efficiency = paired speedup / worker count, not total thread count.
No perf counters are collected until aggregate per-thread accounting exists.

## Verification

Pool checker uses atomic visit counts and verifies each agent exactly once
per generation, uneven partitions, empty ranges, repeated dispatch, shutdown,
and invalid arguments; attempts partial creation failure on a normally absent
CPU (reported if observed). Parallel checker compares each agent against the
serial generic interpreter after every dispatch, including state payloads,
statuses, counters, invalid clocks, reset and destruction. Reference checks
from P3a/P3c retained in release and ASan/UBSan runs (trace disabled for this
increment). Parallel population checks compare all three semantic checksums.
TSan instruments both the benchmark and production library, not merely the pool.
Sanitizer success is evidence for tested scenarios, not proof of race freedom.

## Reports

`raw.csv`: timing records, CPU IDs, wall/CPU durations, checksums.
`summary.csv`: median update time, CPU ns/agent, effective CPUs, paired speedup,
worker efficiency, 60-FPS budget percentage, spread/classification.
`metadata.json`: compiler, options, fingerprints, CPU topology where available.
Logs: builds, checkers and each process. The synthetic independent-agent workload
is not a proof that arbitrary user callbacks can execute concurrently.
