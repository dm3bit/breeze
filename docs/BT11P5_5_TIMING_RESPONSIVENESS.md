# BT11P.5.5 — Timing and responsiveness

Correctness-only milestone. No production source changes and no timing benchmark.
The existing Unity suite now includes `test_scheduled_timing`, which links the
BT11P.5.4 experimental scheduler and exercises the public Breeze API.

## Contract established by implementation and tests

* Scheduling frames, simulation seconds and actual decorator visits are distinct.
  The application supplies a finite, nonnegative, nondecreasing simulation clock
  through the existing clock callback. There is no implicit delta-time integration.
  The clock may stay unchanged between ticks. Use simulation time, not the number
  of scheduler invocations; a paused simulation can keep the clock fixed.
* `WaitTime` starts at its first actual activation, not its nominal scheduling
  deadline. It completes on the first visit whose elapsed time reaches the duration.
  `RandomWaitTime` draws once per activation (except equal bounds); an aborted
  activation draws again on reentry. A skipped visit does not draw or complete.
* `TimeoutTime` checks elapsed time before visiting the child. At or beyond its
  deadline, it fails and aborts a previously active child without another child
  tick. The cancellation occurs on the next visit, not asynchronously at expiry.
* `CooldownTime` starts from the clock sample preceding a successful child visit.
  It permits a child visit at or after expiry; missed visits are not replayed.
  Existing cooldown interruption and explicit abort semantics remain unchanged.
* Tick-based Timeout, Cooldown and Repeat count actual decorator visits or child
  results according to their existing contracts, not elapsed frames or seconds.
* Frequency migration does not mutate or restart a Breeze instance. A skipped
  deadline produces at most one actual evaluation under the strict coalescing
  scheduler. Running action state remains active until a later visit, explicit
  abort, or destruction. No automatic catch-up ticks are issued.
* Reactive conditions only observe changes when visited. A transient change between
  evaluations may never be observed. Memory composites may not revisit earlier
  conditions even when ticked. Explicit instance abort is synchronous and does not
  need a scheduler collection. Callbacks and scheduling operations must be serialized
  for the same instance; this does not authorize concurrent abort and tick.
* Application-defined actions that integrate time should use actual elapsed simulation
  time since the relevant previous update, not assume a fixed frame delta. Continuous
  movement/physics may need to run outside the tree at a separate update frequency.

## Responsiveness implications

With uninterrupted periodic scheduling at 60 scheduling frames/s, a continuously
eligible reactive condition can wait up to approximately P/60 seconds for its next
observation, assuming regular clock progression and no execution delays. Periods
1, 2, 6 and 30 correspond to approximately 16.7, 33.3, 100 and 500 ms respectively.
This is not a wall-clock deadline guarantee: skipped frames, phase changes,
application stalls, traversal conditions and budget deferral may increase latency.
Time-based completion is observed only at the next relevant visit. Multiple timed
nodes in a sequence can each incur observation delay. Do not promise precise timeout
cancellation for external operations that require independent hard deadlines.

## Reproduction

```
cmake -S . -B build/timing -DCMAKE_BUILD_TYPE=Release -DBREEZE_BUILD_TESTS=ON
cmake --build build/timing -j
ctest --test-dir build/timing --output-on-failure
cmake -S . -B build/timing-san -DCMAKE_BUILD_TYPE=Debug -DBREEZE_BUILD_TESTS=ON -DBREEZE_ENABLE_SANITIZERS=ON
cmake --build build/timing-san -j
ctest --test-dir build/timing-san -R '^test_scheduled_timing$' --output-on-failure
```

Nine new Unity cases exercise irregular and repeated time samples, actual dynamic
frequency migration, random draw lifecycle, timeout cancellation, cooldown expiry,
tick-based decorators, reactive preemption and coalesced skipped deadlines. Existing
unit suites cover invalid clocks, abort/reset, memory/parallel semantics and other
node boundaries. This is not exhaustive integration testing of every tree topology
or application clock; no performance claims are made. Next: explicit sleep/wake
feasibility, with application-owned wake sources and no automatic dependency tracking.
