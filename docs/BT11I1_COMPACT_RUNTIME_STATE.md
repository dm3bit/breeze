# BT11I.1 — Compact production runtime state

Production integration, not a new executor. The generic runtime remains authoritative. Public headers, callback contracts, scheduler implementations and experimental baselines are unchanged.

## Changes

- Finalization tries preorder and descending-alignment state layouts, keeping the smaller valid layout (preorder on ties). Regions remain stable within an alignment class. Built-in state and custom action payloads are independent aligned regions. No allocation is added; finalization makes additional passes over the shared tree. Odd-sized aligned custom payloads can favor preorder, so packing is not unconditional.
- Parallel child cache stores four states in a `uint8_t` instead of an enum object. Declaration order, cached completion, cancellation and inspection are unchanged.
- Fixed waits store two double timestamps instead of two timestamps, duration and an initialization flag. Duration is in immutable copied configuration. Random waits retain their sampled duration. A negative previous timestamp denotes initial entry; accepted clock values are finite and nonnegative. Clock precision, backward-clock detection, random sampling and action lifecycle are unchanged.
- Retain 32-bit absolute composite cursors, full-width `size_t` decorator counters, double timed-decorator state, action lifecycle flags and arbitrary supported user state. No packed/unaligned accesses, hardcoded topology, per-tick width dispatch or public API changes.

The physical order of instance regions is not node order. Stateful indices, traversal, trace and cancellation retain preorder semantics. External storage is queried anew with `breeze_instance_get_storage_size` and `breeze_instance_get_storage_alignment`; do not persist raw instances or reuse a stride from another build. Layout is private, not a serialized format.

## Local verification and measurements

All 28 CTest targets passed under GCC Release (trace off and on), Clang Release and Clang ASan/UBSan. Baseline GCC Release also passed 28/28. Added layout checks for disjoint regions, packing savings, a case where preorder is smaller, and a running child index of 301. Existing tests cover custom allocation, overflow, copied trees, cancellation, inspection, trace, time semantics and full-width repetition. Clang emits an existing missing-final-newline warning in `test_breeze.c`.

64-bit local layout probe (trace off), bytes:

| Shape | State before / after | Aligned stride before / after |
|---|---:|---:|
| Guard | 226 / 181 | 264 / 216 |
| Stateless condition | 0 / 0 | 32 / 32 |
| Fixed wait | 40 / 17 | 72 / 56 |
| Parallel, eight max-aligned custom action payloads | 416 / 272 | 448 / 304 |

Guard combined stride with existing 120-byte context: 384 -> 336 B, saving 4.8 MB per 100,000 instances (12.5% combined, 18.18% instance). The fixed-topology V6b stride of 192 B is a reference, not a general runtime guarantee.

Matched local production benchmark: GCC 14.2.0 Release, no LTO/trace, CPU 0 affinity, 100k agents, 30 warmup / 120 measured frames, three repetitions, alternating baseline/candidate order. Uncontrolled container power/load; median of per-run statistics in microseconds:

| Workload | Baseline mean | Candidate mean | Baseline P99 | Candidate P99 |
|---|---:|---:|---:|---:|
| All active | 6356.48 | 6272.64 | 10500.36 | 9029.90 |
| Mixed ordered | 2664.41 | 2615.93 | 4110.88 | 4000.65 |

All 12 runs match evaluation counts and ordered/status/application/destruction digests within each workload. Maximum individual mixed candidate frame was 27.20 ms versus 6.17 ms baseline; all-active maxima 36.09 vs 35.39 ms. A preceding timing run varied in the opposite direction for all-active mean. Treat local latency as inconclusive, not a speedup claim. Construction overhead of the extra layout passes has not been benchmarked. User hardware acceptance pending.

## Reproduce

Use a clean separate checkout of the accepted pre-integration baseline (e.g. `git worktree add --detach ../breeze-bt11p-base bt11p-research-complete`). Apply this patch only to the candidate checkout. Ensure vendor submodules are available in the worktree if running tests there.

```sh
cmake -S . -B build/bt11i1 -DCMAKE_BUILD_TYPE=Release -DBREEZE_BUILD_TESTS=ON
cmake --build build/bt11i1 -j
ctest --test-dir build/bt11i1 --output-on-failure
python3 scripts/run_bt11i1.py --baseline ../breeze-bt11p-base --cc gcc --cpu 0
```

The runner builds baseline and candidate from separate sources using the same settings, verifies unchanged benchmark inputs, records source hashes, reports layout/raw/sample/summary CSV, compares semantic digests and runs only 12 timing cases by default. It reuses `bench_population_5_2.c` directly. The caller must select the intended clean baseline; the runner records fingerprints rather than guessing a baseline commit. Historical fixed-offset executors and fingerprinted BT11P scripts must still be run against their original baseline checkout, not the new production layout. Do not update historical fingerprints to make old comparisons pass.

## Decision and limitations

The measured storage reduction is meaningful on its own. Do not introduce more elaborate cursor widths, bit packing or timer encoding solely to reproduce V6b. Leave header, timed decorators and counters unchanged in this stage. If user measurements do not reveal a material performance regression, accept this compact general layout and proceed to BT11I.2. The compact layout alone does not establish the 1–2% frame-budget target for active populations.
