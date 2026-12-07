# BT11P.4.3 — Dynamic contiguous scheduling

Experimental Linux/POSIX benchmark only. No production API changes. Apply after
BT11P.4.1. V6b, shared immutable tree, linear traversal, no explicit prefetch.
One coordinator, synchronous dispatch, disjoint agent state and thread-safe
callbacks. Do not call pool dispatch concurrently, recursively or during destroy.

## Policies

- Static: equal contiguous ranges (same quotient/remainder rule as BT11P.4.1).
- Weighted: integer positive capacity weights supplied by caller; boundaries
  floor(count * cumulative_weight / total_weight). No CPU-specific policy built
  into scheduler. Weights 1..10000; count and block size at most 1,000,000.
- Dynamic: atomic relaxed fetch-add of block index, reset at each dispatch;
  each valid index owns one disjoint contiguous block, final block clipped.
  Mutex/condition-variable generation publication and completion establish
  inter-sweep visibility. Atomic cursor does not itself publish agent state.
  One failed acquisition per worker per sweep; no per-job allocation.

## Commands

Quick (CPU IDs from the development laptop; adjust for other hosts):

    python3 scripts/run_bt11p4_3.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --quick --repeats 1

Homogeneous P-cores:

    python3 scripts/run_bt11p4_3.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --counts 100000 --sweeps 512 --repeats 3

Mixed physical cores (2:1 capacity is a workload-specific test hypothesis):

    python3 scripts/run_bt11p4_3.py --cc gcc --cpus 0 1 3 6 8 10 12 13 14 15 16 17 18 19 --workers 14 --weights 2 2 2 2 2 2 1 1 1 1 1 1 1 1 --counts 100000 --sweeps 512 --repeats 3

Default dynamic blocks: 128,256,512,1024. Override with --blocks.
Worker count selects prefix of CPU list; weights follow same prefix.
Serial and coordinator use first CPU. No weights option means weighted variant
is omitted. 256 warm-up sweeps; 512 measured sweeps by default; max 65,000.
Timing cases randomized deterministically within repetition and phase.
No hardware counters. Output includes mean update latency per run, median
across repetitions, aggregate process CPU time, matched speedup and ratio
versus equal static on same worker count (lower ratio is better).

Separate profiling processes (one per parallel configuration/phase) report
worker agents, jobs, active wall time and finish lag relative to last worker.
They validate total visits and semantic checksums. Active time includes block
acquisition, callbacks and OS preemption; finish lag is not CPU idle time.
Profiling does not contribute timings to summary.csv. --no-profile disables
performance-run profiling but not correctness verification. Local counters and
policy branches remain in unprofiled path; no per-job clock or shared diagnostic
counter updates. Static references in this executable share new bookkeeping;
not an instruction-identical reproduction of the old BT11P.4.1 executable.

## Verification

Run with --sanitizers --verify-only or separately --tsan --verify-only.
Runner builds production library with instrumentation, checks worker coverage,
compares generic vs parallel states (static, weighted, dynamic), and verifies
serial/parallel status, application and destruction checksums at 1 and 257.
Pool checker covers 1,2,7,257 agents, 1..4 workers where allowed, equal/weighted
and dynamic blocks 1,128,512, 512 generations per case. Per-agent checker uses
257 agents, 1024 ticks, periodic resets, invalid/backward clocks, dynamic block128.

Local verification used GCC 14.2, 4 logical CPUs in constrained environment:
release quick runner with 2/4 workers and synthetic weights 2,2,1,1 (26 timing
cases, 24 separate profile cases), 80 pool cases, 789504 differential comparisons.
Targeted ASan/UBSan and TSan pool and differential tests independently passed
using unchanged instrumented production libraries from BT11P.4.1 and newly
compiled instrumented experimental sources. Full fresh sanitizer runner and
controlled large-population performance remain pending. No Clang run.

## Decision gate

Adopt dynamic scheduling only if meaningful repeatable latency or CPU-cost
benefits justify overhead. Preserve static for efficient homogeneous workloads.
Prefer weighted if it captures similar benefits without per-block atomics.
Keep worker count, weights, block size and affinity external to Breeze; no
universal hardware defaults inferred from laptop benchmarks. No real-game
shared-state safety or cross-hardware performance guarantee follows from these
independent-agent experiments.
