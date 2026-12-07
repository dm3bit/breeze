# BT11I.5 — Periodic and dynamic scheduling

## Scope

Production integration of BT11P.5.2b.1 (sparse grouped CSR, ordered small-run
merge, direct buckets), BT11P.5.3a (balanced ordinal assignment) and BT11P.5.4
(dynamic frequency bitmaps). No changes to the interpreter, instances, batch
execution, or experimental schedulers. Weighted assignment, bounded recovery,
explicit sleep/wake and worker-pool ownership are outside this milestone.

The public declarations are in `include/breeze.h`; implementation is in
`src/scheduler.c`. The scheduler owns its configuration and scratch storage, not
instances, application contexts, jobs, or threads. The population is fixed at
construction. The application guarantees that selected slots are live and that
all submitted batch jobs complete before reusing the selection or modifying
instance storage. All scheduler calls require external serialization.

## Usage

```c
/* slots[i].period is the application's chosen positive period. */
breeze_error_t error = breeze_schedule_balance(slots, count, NULL);
if (error != BREEZE_ERROR_NONE) {
    /* Handle failure. */
}
```

Check the error before constructing the scheduler. Balanced assignment is the
recommended initial policy, not an implicit override of explicit phases. It
assigns each slot its ordinal among slots with the same period, modulo period.
It does not balance different periods' costs or coordinate remainders across
periods. Explicit phases are also supported. Both constructors copy their input.

```c
breeze_scheduler_t* scheduler = NULL;
const uint32_t periods[] = {1, 2, 6, 30};
error = breeze_scheduler_create_dynamic(
    slots, count, periods, 4, NULL, &scheduler
);
/* Alternatively: breeze_scheduler_create_static(slots, count, NULL, &scheduler). */
```

After successful construction, allocate caller-owned `size_t due[count]` and
`breeze_batch_result_t results[count]` (use heap storage for large populations).
For each update, optionally migrate dynamic slots, then collect and execute:

```c
size_t written;
error = breeze_scheduler_collect(
    scheduler, frame, due, count, &written, BREEZE_SCHEDULE_ORDERED
);
if (error == BREEZE_ERROR_NONE) {
    error = breeze_tick_indexed(&population, due, written, results);
    /* If traversal succeeds, inspect every results[i].error. */
}
```

Parallel application job systems can partition the unique due list into
nonoverlapping ranges with disjoint result buffers. Ordered collection does not
imply global callback order when jobs run concurrently. Direct static collection
is explicitly selected when callback ordering is not important. Destroy the
scheduler with `breeze_scheduler_destroy` after the last use; this does not
cancel or destroy any behavior tree instance.

## Timing and migration contract

* Periods are integer frame intervals, phases are in `[0, period)`; this module
  does not provide a clock or convert elapsed seconds into frames.
* First collection covers `[0, frame]`, later collections cover
  `(last_frame, frame]`. Missed deadlines are coalesced, not replayed. Every due
  slot is emitted once. A repeated/decreasing frame, insufficient population-wide
  output capacity, NULL required output, or unsupported order fails without
  advancing time or writing output. `UINT64_MAX` is a valid terminal frame.
* Dynamic `set` changes a slot's period and explicit phase. `set_period` selects
  the least-populated phase in the target group (ties lowest phase); a request
  for the current period is a no-op. Before the first collection a change replaces
  the initial configuration; later it replaces the schedule for the entire
  interval after the last successful collection. There is no independent
  mutation timestamp, immediate evaluation, cancellation or runtime-state reset.
* A successful collection consumes the interval even if a later application job
  fails. It is not an acknowledgement or retry queue. Time-based decorators still
  observe the application's clock at actual visits. Tick-based decorators count
  actual visits, and reactive preemption is observed at visits, not continuously.
* Fixed population includes all slot indices, with no inactive-slot tracking yet.
  Explicit sleep/wake is BT11I.6. Dynamic creation/destruction or slot reuse must
  be coordinated by the caller; this milestone does not introduce a population
  lifetime manager.

## Representation and allocation

Static mode stores only occupied period/phase buckets and a CSR index array;
periods may span the full positive `uint32_t` range. Collection uses binary
search for due phase ranges, single-run and complete-population shortcuts,
small-width merge (up to four runs) and a heap fallback. Direct order is period,
phase, index. There is no automatic order switch. Dynamic mode accepts a copied
list of distinct positive configured periods (not necessarily harmonic), with
`sum(periods) <= UINT32_MAX`. One bitmap per configured phase, membership and
population counters are allocated up front; active bitmap pointers are scratch.
Membership is one byte for <=256 buckets, otherwise four bytes. All-due shortcut
and portable bit enumeration retain the accepted research algorithm.

Let N be population, B occupied static buckets or total configured dynamic
buckets, G groups, and W=ceil(N/64). Static retained storage is O(N+B+G),
independent of the maximum period. Dynamic retained storage is O(B*W+N+B+G).
Explicit dynamic migration looks up the configured period in O(G), then updates
membership in O(1); automatic phase selection additionally scans O(period).
Large periods in dynamic mode are intentionally expensive: choose a small,
bounded set of AI LOD frequencies. The arithmetic upper bound is not a practical
memory budget. No membership rebuild or steady-state allocation is required.

NULL allocator uses the default; custom descriptors follow the established
Breeze allocation contract. Construction and balanced assignment may allocate;
all requested temporary and retained memory uses that allocator. Construction
uses an in-place heap sort rather than libc qsort (which may use hidden scratch
allocations). It may cost more construction time. Array sizes are checked against
PTRDIFF_MAX before allocation. Population is limited to UINT32_MAX (and smaller
platform object-size bounds). Partial construction releases exact requested sizes;
failed constructors leave the output pointer unchanged. Destruction is NULL-safe.

## Acceptance

GCC Release and Clang Debug/trace/ASan/UBSan: 40/40 CTest targets each, including
examples. New Unity target: five tests, including 8,640 independent reference
comparisons across static ordered, static direct and dynamic collection (two
frequency sets, six population sizes including empty and bitmap word boundaries,
240 frames, explicit and least-populated migrations, skipped and terminal frames).
Also tests invalid calls, large sparse periods, balanced assignment, exact
allocator release sizes and injected allocation failures, and real indexed batch
execution. No ThreadSanitizer claim; scheduler is serialized by contract.

Run the focused comparison on the same production library and historical
research sources (no baseline worktree required):

```sh
python3 scripts/run_bt11i5.py --cc gcc --cpu 0
```

24 runs by default: 100,000 slots, 30 warmup + 120 measured frames, three
repetitions, four paired scenarios (static ordered, static direct, dynamic no
migration, dynamic 1% migration with a seven-frame advance every eleventh step).
Checks per-frame due counts and order digests for both implementations including
warmup. Uses the existing BT11P.5.2/3a/4 sources and verifies initial balance.
The scheduler-only timing excludes input generation, construction, hashing,
behavior ticks and worker dispatch. Construction is reported separately; retained
storage excludes the shared output array and benchmark-only slot/request arrays.

Final local run: all 24 runs matched (3,600 total frame records including warmup).
Median per-run mean total time in microseconds (research -> production): ordered
37.73 -> 38.14; direct 18.98 -> 17.35; dynamic 53.93 -> 58.82; dynamic migration/gaps
269.64 -> 298.95. Retained bytes: static 400900 -> 400980; dynamic 588016 -> 588480.
Local dynamic path is slower, and construction overhead increases; controlled
hardware acceptance is pending. No overall behavior-tree frame-budget or speedup
claim follows from this scheduler-only benchmark. Combined production acceptance
will measure scheduling, batch dispatch, ticks and sleep/wake together.
