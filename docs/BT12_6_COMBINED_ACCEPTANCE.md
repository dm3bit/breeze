# BT12.6 — Combined advanced selector acceptance

No production source/header changes. This milestone adds a practical example,
combined population benchmark and final cumulative regression procedure.

## Example

`examples/selector_npc_model.h` defines a reusable NPC tree and per-agent
context. `breeze_selector_npc` demonstrates it on a 96-frame scripted timeline:

```
ReactiveSelector
  ReactiveSequence(Death condition, Death)
  ReactiveSequence(Stun condition, RecoverFromStun)
  ReactiveSequence(Enemy condition,
    ReactiveUtilitySelector(threshold=0.15,
      Retreat, TakeCover, Reload, Flank,
      WeightedSelector(LightAttack=60, HeavyAttack=25, SpecialAttack=15)))
  MemoryUtilitySelector(InvestigateNoise, Patrol,
    RandomSelector(Rest, LookAround, Wander))
```

Scores are application callbacks, not a library-owned utility framework.
SpecialAttack deliberately fails on entry to exercise fallback. Running
behaviors use caller-owned instance state; scripted phase changes make
preemption and priority overrides observable. Death/stun are temporary inputs
in this synthetic fixture, not a realistic game-world death model. The LCG
has separate reproducible state per agent (not a guarantee of statistically
independent streams); score counters are diagnostic only. Each callback
balances enter/exit counts and detects invalid same-action lifecycle use.

## Acceptance procedure (Linux)

```
python3 scripts/run_bt12_6.py --cc clang --cpus 0,2,4,6 --verify-only --sanitizers
python3 scripts/run_bt12_6.py --cc gcc --cpus 0,2,4,6
python3 scripts/run_bt11i2.py --baseline ../breeze-bt11i-base --cc gcc --cpu 0 --frames 60 --out benchmark-results/bt12_6-regression
```

Select distinct available CPUs. The cumulative baseline must be the completed
BT11I.7 production snapshot, not BT12.4/5 or the original BT11 commit.
`scripts/bt12_6-baseline-fingerprints.json` records all 27 source/header SHA-256
values from the accepted BT11I.7 archive. Compare that manifest with the
`baseline_hashes` in the cumulative regression metadata before accepting.
The existing regression runner also requires identical shared benchmark files
in both checkouts. The historical baseline benchmark code is not modified.

The new runner uses the production batch and dynamic scheduler APIs and the
existing external BT11P.4.4 worker pool. Four workloads (full, dynamic mixed,
50% sleeping, 90% sleeping), serial and four-participant parallel, three
repetitions, 100,000 slots, 30 warmup and 120 measured frames (24 runs).
Mixed frequencies use periods 1/2/6/30 and shares 5/15/30/50%. Wake workloads
submit 100 explicit targets per frame, twice per target to exercise coalescing.
Verification mode uses 257 slots, 5 warmup and 24 measured frames, block size
7 and one repetition (8 runs); a reference scan checks the due list. Each
configuration runs the complete CTest suite. All comparisons check selection
and status hashes per frame, final context and destruction hashes, allocation
accounting and coverage counters; full workload must exercise both utility
policies and both random selector families as well as cancellation.

Measured time includes request submission, scheduling, sampling synthetic
inputs, batch execution and external dispatch, not event discovery or hash
calculation. Process CPU time includes all participating threads. Allocation
measurements exclude thread stacks, worker-pool bookkeeping, allocator overhead
and temporary application setup arrays. This is not whole-process RSS.

## Local results (GCC Release, CPUs 0,1,2,3)

Medians of per-run means, microseconds:

| Workload | Serial | Parallel | Parallel P99 | Serial CPU | Parallel CPU |
|---|---:|---:|---:|---:|---:|
| full | 8439.54 | 3284.78 | 5522.11 | 8438.17 | 12681.56 |
| dynamic | 3181.09 | 1248.56 | 2069.06 | 3181.13 | 4389.59 |
| sleep50 | 1572.92 | 682.89 | 1137.34 | 1574.47 | 2254.51 |
| sleep90 | 294.28 | 218.18 | 377.75 | 295.08 | 550.55 |

Instance stride 304 B; context 308 B including diagnostics; shared tree 3782 B.
Wake-enabled persistent requested bytes 63,417,278, excluding costs listed
above. This is a different tree/context than GuardAI; these figures do not
isolate selector overhead. No claim of universal latency or memory guarantees.

GCC Release and Clang ASan/UBSan+trace CTest: 44/44 each. Shortened comparisons:
8/8 each, full comparisons 24/24 (94,215,786 measured evaluations). All
semantic digests match within workloads and all tracked allocations are freed.
ThreadSanitizer not run; shared application callback race freedom not established.

Cumulative ordinary GuardAI comparison, 12/12 exact digests, 60 measured
frames, GCC Release CPU 0: full baseline 5669.49 us vs candidate 5876.23 us
(+3.65%); mixed 2179.92 vs 2255.66 us (+3.47%). Ordinary instance strides
remain 32/56/216/304 bytes (condition/wait/GuardAI/aligned parallel).
Local timing is noisy (full candidate P99 median 25.30 ms); hardware acceptance
is pending. No production changes or further optimization research planned.
