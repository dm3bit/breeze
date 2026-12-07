# BT11I.6 — Explicit sleep/wake

Production integration of the accepted BT11P.6 bitmap design. No changes to the
interpreter, instance state, batch API, or static scheduler algorithm.

## API and semantics

Enable explicitly on a dynamic scheduler with `breeze_scheduler_enable_wake`.
All slots start awake, with no requests. Enabling is idempotent before the
terminal frame; allocation failure leaves the previous periodic scheduler intact.
Static schedulers reject enable and wake operations. Empty dynamic populations
need no bitmap allocation. There is no disable operation.

- `breeze_scheduler_set_awake(s, i, false)` suppresses periodic evaluation only.
- `breeze_scheduler_request(s, i)` schedules one evaluation at the next successful
  collection, even if asleep. Duplicate requests coalesce; sleep does not clear a
  pending request, and a request does not resume periodic scheduling.
- `breeze_scheduler_set_awake(s, i, true)` resumes periodic eligibility, without
  requesting an immediate evaluation. Combine resume and request if desired.
- Changes, including frequency migration, apply to the entire uncollected frame
  interval. Continue collecting while agents sleep; previously collected sleeping
  intervals are never replayed. A skipped interval spanning an awake-state change
  is evaluated using the current state, not a historical timeline.
- Collection emits unique ascending indices, consumes requests only on success,
  and retains the existing full-population output-capacity requirement. Terminal
  `UINT64_MAX` rejects later mutations and collections.
- All scheduler calls are serialized. No automatic events, timer wakeups, thread-safe
  submission, action cancellation, or instance state changes. The application owns
  event discovery, slot lifetime and deciding whether sleeping is safe.

## Implementation and cost

One optional allocation holds awake and requested bitmaps, each ceil(N/64) words.
The final awake word is masked. The periodic path retains its existing shortcuts;
only a null-pointer check selects the optional wake path. On 64-bit targets the
scheduler object adds one pointer (typically 8 bytes), even when disabled.
At 100,000 slots the bitmaps add 25,008 bytes, excluding that pointer. No steady
state allocation. The collector reuses prepared active phase pointers, skips
periodic bitmap reads for all-asleep words, and uses the awake word directly when
all periodic slots are due. Requests are ORed in and consumed while enumerating.

## Verification

`test_scheduler` now has seven Unity tests, including 61,920 differential
collections (2 period configurations x 258 population sizes x 120 steps),
terminal collections, invalid-call isolation, idempotent enable, allocator
failure/retry, automatic frequency migration and no steady-state allocations.
The reference enumerates each frame in a skipped interval independently. The
production scheduler supports non-harmonic periods and >256 phase buckets.
The existing timing tests now exercise production wake on running actions and
WaitTime, including sleep, duplicate requests, resume and cancellation.

Local GCC Release and Clang Debug with ASan/UBSan/trace: 40/40 CTest targets.

## Acceptance runner

`python3 scripts/run_bt11i6.py --cc gcc --cpu 0`

Compares the accepted experimental wake scheduler against production using the
same current production GuardAI runtime and identical serial scalar traversal.
100,000 slots, balanced mixed periods, 0/50/90/100% sleeping, 100 request targets
per frame (each submitted twice), 30 warmup and 120 measured frames, three
repetitions, alternating variant order. 24 runs. Frame due counts, ordered status
hashes and final state/destruction digests must match, including warmup. Timing
includes request submission and collection; total includes input sampling and
scalar ticks. No event-discovery cost or parallel dispatch. Sleeping membership
is fixed during the timed workload; mutations are covered by correctness tests.

Local GCC 14.2, CPU 0, Release without trace/LTO: all 24 runs match. Median mean
request+collection latency (research/production, microseconds): 0% 81.99/68.09;
50% 47.62/41.64; 90% 19.98/18.71; 100% 2.12/2.04. Total latency is noisy; 90%
production mean 227.38 us, P99 893.42 us, not a reliable tail-latency acceptance.
Controlled hardware acceptance pending. Combined parallel/scheduler acceptance
belongs to BT11I.7. Historical benchmark sources are unchanged.
