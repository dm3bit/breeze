# BT11P.5.3b.1 — Weighted phase assignment

Experimental only. Keep the BT11P.5.3a policies, scheduler, public API and runtime unchanged. A weight is a positive uint16_t estimate of per-evaluation work, not a time measurement. The input slots provide periods; only phases are replaced. Supported periods are 1, 2, 6 and 30. Arrays must not overlap. Validation precedes writes. No allocations or retained state.

Process groups shortest-period first. Greedy visits agents in original index order and selects the phase with the minimum sum of current cycle loads, ties to lowest phase. This is a heuristic, not a globally optimal partition. Locality uses blocks of eight complete phase rounds per group (or a final partial block). It chooses a cyclic rotation of ordinal phases minimizing resulting cycle peak, then range, then rotation. Within each block the ordinal stride is preserved; between blocks it may change. Eight rounds is an experimental parameter, not a measured optimum. Neither policy guarantees count balance or better latency. Even uniform locality assignments need not achieve globally optimal remainder balance.

The fixed cycle and positive 16-bit weights bound arithmetic: the sum across the cycle is at most 30 * UINT32_MAX * UINT16_MAX, within uint64_t. Both policies are linear in population size for these fixed periods; four group scans follow input validation. Explicit local arrays for greedy are 240 B of loads plus 960 B index workspace (compiler may eliminate unused workspace); locality additionally uses 240 B block sums. Caller weights require 2 bytes/agent if stored, but can be discarded after assignment. No scheduling-loop overhead is added.

Run:

```
python3 scripts/run_bt11p5_3b1.py --cc gcc --verify-only --sanitizers
python3 scripts/run_bt11p5_3b1.py --cc gcc --cpu 0
```

The runner retains compiler flags, fingerprints, logs and cycle/summary CSV. It reuses the reference, grouped and static phase checks. The new checker covers sizes 0–257, three distributions, six weight patterns (uniform, varied, phase-correlated, clustered, extreme mixed and extreme uniform), four policies, deterministic assignments, exact ordered due lists, cycle counts and weighted totals, invalid inputs and locality block strides. Report mode covers 1k/10k/100k/100002, three distributions and first four weight patterns, four policies. CPU time is a single `clock()` sample of the assignment itself (existing periods prefilled for weighted policies); it is coarse, not an acceptance latency benchmark and excludes weight generation. Cycle metrics are exact model quantities; no runtime performance claim is made. The phase-correlated fixture puts weight 8 at every 30th agent and weight 1 elsewhere; it deliberately exposes ordinal aliasing. Weighted policies may perform worse than the count baseline for other patterns; inspect all results. Runtime workloads, measured latency and memory locality remain BT11P.5.3b.2.
