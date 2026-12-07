# BT11P.6 — Explicit sleep/wake

This is a focused experiment, not a production API. It builds on BT11P.5.4's
fixed population and four period classes (1, 2, 6, 30). Existing scheduler
and production runtime sources remain unchanged.

## Contract

* Initially all agents are awake. `bt6_set_awake(false)` suppresses periodic
  evaluations without changing the tree instance, action lifecycle or frequency.
* `bt6_request` requests one evaluation at the next successful collection,
  whether awake or asleep. Repeated requests and coincident periodic deadlines
  coalesce. Requests survive sleep/resume and rejected collections.
* `bt6_set_awake(true)` resumes periodic eligibility, not an immediate evaluation.
  To resume and evaluate promptly, call both resume and request.
* Configuration changes apply to the interval after the last global collection,
  not the last individual tick. No replay of missed sleeping-period deadlines.
* `bt6_set` changes period/phase even while sleeping. A request is unaffected.
* Output is unique and ascending. Frames strictly increase; `UINT64_MAX` is
  terminal. Capacity must cover the whole population. Invalid calls do not consume
  requests. Collection commits delivery; no acknowledgement or rollback.
* All calls must be serialized, outside the execution of the collected batch.
  The application must queue callback/thread requests for the next collection.
  Requests are not an asynchronous event system and do not store payloads.

The scheduler owns two additional word arrays, awake and requested. Their
combined requested size is 2 * ceil(N/64) * 8 bytes (25,008 bytes at N=100,000),
plus two pointers. Migration and request operations allocate nothing. Collection
combines due period bitmaps, masks by awake membership, ORs explicit requests,
then enumerates ascending indices while consuming requests. Words with no awake
members skip periodic bitmap reads. There is no all-due shortcut in this probe.
This still scans bitmap words even with no awake agents; sparse queues are not
investigated. It directly reads the experimental BT11P.5.4 representation rather
than changing it or introducing a public dependency.

Sleeping is an application decision, not a tree status. A sleeping running
operation is not aborted, and timers/conditions cannot cause an evaluation by
themselves. Applications must arrange relevant external events/timer wakeups,
keep necessary continuous simulation outside the behavior tree, and explicitly
abort when cancellation is intended. A one-shot request leaves the agent asleep.

## Verification and benchmark

`bt11p6_check` compares exact ordered outputs with an independent nominal-frame
oracle for 30,960 collections, exercising migration, sleep/resume, duplicate
requests, skipped frames, rejected collections and terminal boundaries.
Two additional Unity cases verify continuation and elapsed-time completion.

`python3 scripts/run_bt11p6.py --cc gcc --verify-only --sanitizers`

`python3 scripts/run_bt11p6.py --cc gcc --cpu 0`

The default probe uses 100,000 agents, mixed frequencies, 0/50/90/100 percent
sleeping, 30 warmup and 120 measured frames, three repetitions and three modes
(36 runs). Sleep groups are fixed in blocks of 20 agents to keep the four
frequency classes represented proportionally. Requests are generated
deterministically for 0.1% of the population each frame, twice per agent in the
bitmap implementation (the scan implementation stores the same boolean request).

* poll: same bitmap collector and requests, but all agents periodically awake;
* scan: per-agent mutable scan with sleep and explicit requests;
* bitmap: bitmap collector with sleep and explicit requests.

Measured interval includes request generation, admission, generic guard runtime
execution, input sampling and status hashing, not construction or destruction.
Scan and bitmap must match per-frame count, ordered status digest and final
application/destruction digest (including warmup). Poll and bitmap match only
for zero sleep; reduced polling intentionally changes application histories.
This is a synthetic opportunity estimate, not proof that a real application
can safely suspend a particular fraction of agents. Event discovery, timer
management, thread synchronization, dynamic sleep churn performance and actual
SLY integration are outside scope. No additional optimization is required to
close this experiment unless verification exposes a defect.
