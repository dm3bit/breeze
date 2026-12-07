# BT11P.4.4 — Synchronization and allocation alignment

Experimental only; production Breeze is unchanged. Use GCC on Linux. Requires BT11P.4.3 and its dependencies. No hardware topology is hardcoded.

## Design

A 2x2 comparison of dynamic block scheduling with the same participant count: coordinator waits versus coordinator processes blocks (one fewer spawned thread), ordinary allocation versus explicitly 64-byte-aligned allocation. The coordinator is pinned to CPU slot 0 by the benchmark; the pool does not pin the caller. Both modes retain synchronous condition-variable dispatch/completion and the same atomic cursor. One participant means no spawned workers in participating mode. The coordinator's completion is accounted for under the same mutex as all other workers. No new per-agent storage. Explicit alignment rounds allocation sizes up to multiples of 64, and zeroes the guard region. Bases and strides determine whether agent boundaries share lines: with 192/120-byte strides, aligned bases and a block multiple of 8 align both boundaries for 64-byte lines. This does not eliminate other sources of coherence traffic, and 64 is an experimental parameter, not a correctness assumption. Ordinary allocation can already be aligned; inspect modulo values. Allocation placement changes can affect performance independently of false sharing. No claim of isolated coherence measurement.

Empty dispatch uses a count of one and a no-op callback per participant, static scheduling, without population allocation, including mutex, wakeup, completion and result reduction. It measures the empty-path cost, not the exact overhead of a loaded dynamic dispatch; do not subtract it from population timings. No spin waiting is introduced. The pool supports one coordinator and nonrecursive synchronous dispatch only.

## Commands

```
python3 scripts/run_bt11p4_4.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --quick --repeats 1
python3 scripts/run_bt11p4_4.py --cc gcc --cpus 0 1 3 6 8 10 --workers 4 6 --counts 100000 --blocks 1024 --sweeps 512 --repeats 3
python3 scripts/run_bt11p4_4.py --cc gcc --cpus 0 1 3 6 8 10 12 13 14 15 16 17 18 19 --workers 14 --counts 100000 --blocks 512 --sweeps 512 --repeats 3
```

CPU lists above are specific to the previously reported laptop; use distinct allowed CPUs on other hosts. Use `--sanitizers --verify-only` or `--tsan --verify-only` separately. The latter modes do not time empty dispatches. Each timing process checks status, application and destruction digests. `raw.csv` records both allocation bases modulo 64, participant count, mode, elapsed and process CPU time. `summary.csv` compares paired ratios vs wait/ordinary baseline, isolates participation at fixed allocation and alignment at fixed participation. Ratio <1 favors candidate. `empty.csv` records raw empty dispatch wall and CPU time per update. `--empty-sweeps` defaults to 4096. `--blocks` takes exactly one block size. 256 warmup, 512 measured sweeps by default. Quick uses 1000 agents and 32 measured sweeps.

## Acceptance

Retain participation or alignment only if useful at a fixed participant count, with comparable aggregate CPU time. Prefer straightforward condition-variable synchronization unless empty dispatch costs justify additional mechanisms. Do not infer actual false-sharing traffic from timing alone. No new production dependencies, portable fallback remains unchanged.
