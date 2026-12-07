# BT12.3 — Weighted Random Selector

Implemented against accepted BT12.2 (all 34 baseline comparison fingerprints match the uploaded BT12.2 acceptance archive). No utility selector or dynamic weights in this milestone.

## API and semantics

```c
const breeze_random_selector_desc_t random = {agent_random, NULL};
breeze_builder_weighted_selector(builder, &random);
breeze_builder_action(builder, &light_attack);
breeze_builder_set_child_weight(builder, 0, 60.0);
breeze_builder_action(builder, &heavy_attack);
breeze_builder_set_child_weight(builder, 1, 25.0);
breeze_builder_action(builder, &special_attack);
breeze_builder_set_child_weight(builder, 2, 15.0);
breeze_builder_end(builder);
```

Check all builder return values; errors are sticky until reset. The setter targets an already completed direct child of the currently open weighted selector, using a zero-based ordinal. Default weight is 1.0. Finite nonnegative weights are accepted, zero excludes a child, and all zero returns FAILURE without invoking RNG or children. Negative, NaN and infinite weights are rejected. Repeated assignment replaces the prior weight. Descriptors are copied; RNG parameter targets are borrowed. The memory selector samples positive candidates without replacement per activation. RUNNING retains the child, FAILURE exhausts it, SUCCESS/exhaustion/cancellation clear progress. A sole remaining candidate needs no RNG call. Runtime errors follow existing recovery rules. Sleep retains execution state.

## Implementation

Reuse BT12.2 selection state (8 + 4*k bytes on the tested platform, before alignment, for k direct children). Reuse candidate roots, swap-removal, initialization, cancellation and running-child inspection. A weighted draw scans remaining candidates to find their maximum, sums weights divided by that maximum, then selects by cumulative normalized weight. A 53-bit fraction is assembled from two uniform 32-bit RNG draws (27 high bits and 26 low bits). No sum of original weights is formed; normalization avoids overflow even for DBL_MAX weights. Rounding and finite RNG resolution limit tiny probabilities, and normalized ratios can underflow. Positive candidates are nevertheless retained, and renormalization on subsequent draws allows small weights to be selected after large ones fail. A final positive normalized entry is the rounding fallback. Draw O(k), fallback exhaustion O(k^2), running resume O(1) selector overhead. No runtime allocations.

An optional immutable preorder-indexed double table holds incoming weights. NULL means default 1.0; the table is allocated only when an explicit non-default assignment is made (and retained until reset even if all assignments are later restored). It costs 8 bytes per tree node, shared by instances, plus one pointer in the private tree header; ordinary trees allocate no table. Builder storage grows on demand, uses its own allocator, and copies into the tree allocator domain. Composition copies only weights on internal weighted-selector edges and never inherits a weight from an external parent. No node descriptor growth (72 bytes measured). Inspection exposes BREEZE_INSPECT_WEIGHTED_SELECTOR and breeze_tree_inspect_child_weight; text and DOT label weighted children. No batch or scheduler API changes.

## Verification

GCC Release 42/42 CTest; Clang Debug with tracing and ASan/UBSan 42/42. New Unity suite 9/9: running/fallback/abort, zero and sole candidate, extreme weights, composition/defaults, validation, deterministic-seed 30,000-activation distribution sanity (60/25/15/0), visualization/layout equivalence, allocator failure and no tick allocations, 301 children and builder growth. No separate weighted parallel/sleep benchmark or ThreadSanitizer run. Shared callback synchronization remains application responsibility.

Two 12-run ordinary GuardAI comparisons (100,000 agents, GCC 14.2, Release, CPU 0, 30 warmup, 60 measured, three repetitions) both pass exact semantic digests and preserve all layout measurements (Guard 216 B, condition 32 B, wait 56 B, aligned parallel 304 B). Median run means in microseconds:

| Run | Full base | Full candidate | Mixed base | Mixed candidate |
|---|---:|---:|---:|---:|
| 1 | 5543.81 | 5667.11 | 2082.60 | 2006.73 |
| 2 (final sources) | 5362.03 | 5959.66 | 2321.49 | 3235.37 |

Container timings vary considerably; the second comparison shows a material apparent regression, including a candidate full-frame P99 of 29.52 ms. Do not claim performance neutrality. Controlled hardware acceptance pending. Ordinary GuardAI does not execute the weighted selector; these comparisons do not measure weighted selection throughput. No additional performance optimization in this milestone.

Before applying, preserve accepted BT12.2 as a complete committed checkout (including shared benchmark files). Run the existing comparison harness:

```sh
python3 scripts/run_bt11i2.py --baseline ../breeze-bt12_2-base --cc gcc --cpu 0 --frames 60 --out benchmark-results/bt12_3-regression
```

Next: BT12.4 memory utility selector after acceptance.
