# BT11P.5.4 — Dynamic frequency changes

## Scope and contract

An isolated scheduler probe, not a production API. Fixed population and periods
1, 2, 6, 30; one membership per agent. Explicit migration changes period/phase;
automatic migration chooses the least populated destination phase (lowest phase
on ties), with no change if the period is unchanged. Serialized calls only.
Before first collection changes replace initial configuration; afterward the new
slot applies to the interval (last collected frame, next collection frame].
There is no immediate wake, no preservation of obsolete missed deadlines, and
no change to behavior tree state. A late first collection coalesces all due work.
Collections are ascending, coalesced and strictly monotonic, including the final
UINT64_MAX frame. No migration after that terminal frame. Invalid operations
leave logical state unchanged. Caller must provide population-sized output
and non-overlapping storage. Initialization owns allocations; no copying.

## Representation

39 bitmaps, one byte of membership per agent, 39 size_t population counters.
Explicit migration is O(1), automatic migration O(period), collection scans
occupied due bitmaps and enumerates set bits in ascending order. When all
agents are due it emits the complete index sequence. Migration and collection
allocate nothing. Arbitrary periods, concurrent mutation, population resizing,
recovery and event-driven wakeup are outside this experiment.

## Verification and focused benchmark

Run from repository root:

```
python3 scripts/run_bt11p5_4.py --cc gcc --quick
python3 scripts/run_bt11p5_4.py --cc gcc --verify-only --sanitizers
python3 scripts/run_bt11p5_4.py --cc gcc --cpu 0
```

The check compares exact ordered lists against the existing scan algorithm
with mutable backing slots (the oracle deliberately changes slots only between
collections). It checks every membership bit and population counter, explicit
and automatic assignment, skipped frames, invalid operations, empty populations
and terminal arithmetic. 258 population sizes x 120 collections = 30,960
comparisons, plus terminal checks. GCC/Clang and sanitizer builds supported.

The default benchmark uses 100,000 initially mixed agents, 0/100/1000/10000
explicit migration requests per frame, 30 warmup frames, 120 measured frames,
three repetitions, three implementations (36 runs). Requests are generated
outside timing and reproduced identically across modes; repeated indices and
no-op requests are allowed. Random destination periods are uniform across the
four classes, so distribution changes over time and higher migration rates
also change the due population; compare implementations within each rate,
not latency across rates as a pure migration cost. Automatic phase selection
is verified but not timed. No behavior trees are evaluated.

The mutable scan updates slots directly. The rebuild control rebuilds CSR
on every nonempty request batch, preserving last-frame state; it is a naive
baseline, not an optimized dynamic CSR algorithm. The bitmap owns membership
and does not need to retain input slots. Initial construction, migration
(including rebuilding), collection and their sum are separately reported.
Outputs are hashed outside timing, and counts/digests compared for every frame,
including warmup. Exact list comparisons are performed in the small oracle.
Summary is median of per-run statistics. Requested retained storage includes
scheduler objects and required slots where applicable, not allocator overhead,
construction temporaries, input generation arrays or instrumentation. Output
storage is reported separately. Metadata records actual source fingerprints,
compiler and CPU affinity; fingerprints are recorded, not pinned to a manifest.

## Decision

Use a focused comparison of total migration + collection time, steady-state
cost and storage. Prefer static CSR if no membership changes are needed;
consider bitmap for dynamic fixed-class workloads. No additional experimental
refinement unless a practical integration requirement justifies it. Production
code and previous experiments remain unchanged.
