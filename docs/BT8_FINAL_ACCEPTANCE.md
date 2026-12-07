# BT8 final acceptance

## Production decision

Use BT8.5 with the compact primary dispatcher (BT8.6d V3). No new production
changes are proposed. In the final runner `v0` is BT7 V3 and `v1` is BT8.5 +
BT8.6d V3. This naming differs from the earlier recovery experiment.

The selection was based on correctness, recovered GCC specialization and
near-baseline legacy population estimates. All comparison rows in the ten-run
BT8.6d experiment were classified NOISY. This is a candidate selection, not a
statistically verified equivalence claim. Known point-estimate trade-offs:
GCC inverter + condition +16.37% vs BT7, blocked Cooldown +39.46% vs the
original BT8 implementation (4.85 to 6.83 ns); Clang nested memory +10.11%
and memory continuation +10.42% vs BT7. These estimates were noisy.

## Final benchmark procedure

Apply `scripts/bt86d/v3.patch` to BT8.5 exactly once, if not already applied.
Run `python3 scripts/run_bt86f.py --cpu 0 --cc gcc` and then repeat with clang.
Requires the previous BT7 runners and BT8.6 benchmark package. Four repetitions
by default; 93 paired legacy workloads and 21 new absolute workloads per
compiler. The candidate and reconstructed baseline must match the supplied
production fingerprints. Do not bypass a mismatch: review source changes.

Retain the complete metadata, test logs, manifests, raw results and summaries.
Build and source snapshots may be omitted from the returned archive. A runner
exit of zero confirms collection, not absence of regressions. Review every
REGRESSION, NOISY, LAYOUT_MISMATCH and INCOMPLETE flag. A one-repeat run or a
run skipping tests is diagnostic only. Do not reclassify noisy results as OK.
Treat stable material population regressions as release blockers; review noisy
large changes individually against previous evidence. No new behavior has a
BT7 equivalent: review absolute costs and the prior BT8.6d comparisons.

## Consolidated public behavior contract

- Trees are immutable definitions shared by independent instances. Destroy
  instances before their tree. The builder is non-consuming; finalized trees
  outlive it. Ordinary action/condition parameters and instance contexts are
  borrowed. `_copy` functions and standard helpers copy the outer parameter
  object at append, with independent tree-owned copies on build. Nested
  pointers remain borrowed (including self-references); no deep clone occurs.
- Action state is application-initialized, with fundamental alignment up to
  `max_align_t`. Enter precedes tick; each activation has at most one exit.
  SUCCESS and FAILURE terminate the activation. Interruption produces ABORTED
  for active descendants only. Cancellation does not undo completed callbacks.
- Memory composites resume the running child; reactive composites reevaluate
  from the beginning. A displaced running subtree is aborted after evaluating
  its replacement. Parallel is cooperative, declaration-ordered, caches
  terminal child results and short-circuits on a decisive result.
- WaitUntil/WaitWhile adapt predicates into running actions. WaitTime and
  RandomWaitTime use application simulation seconds; providers must return
  finite nonnegative nondecreasing values. RandomWaitTime draws once on the
  first valid clock sample per activation, except equal bounds. RandomChance
  uses a caller-supplied uniform uint32_t provider; endpoints need no draws.
  No operating-system clock or global RNG is used.
- Timeout(N) allows N child evaluations; a terminal result on the last is
  propagated, otherwise the child is aborted and FAILURE returned. N > 0.
  TimeoutTime checks before evaluating; at the deadline it aborts and fails.
  Zero time never activates the child. Deadlines cannot interrupt a callback
  already executing. Time decorator provider parameters are borrowed.
- Cooldown(N) blocks the next N visits after SUCCESS; CooldownTime blocks
  until the specified elapsed time from the pre-evaluation clock sample at
  successful completion. Zero is allowed. Blocked returns FAILURE. Failure
  or interruption does not initiate cooldown. Invalid clock samples fail
  closed and do not erase existing cooldown history.
- Completed cooldown history survives internal subtree interruption, including
  timeout and Parallel cleanup. Explicit instance abort and invalid-status
  recovery clear history as well as outstanding progress. Destroy performs
  full cleanup. Repeated explicit abort is safe for a valid inactive instance.
- Finite Repeat/Retry and all three unbounded variants evaluate their child
  at most once per visit. RepeatForever propagates failure, RepeatUntilFailure
  maps failure to success, RetryUntilSuccess propagates success; other normal
  child outcomes produce RUNNING. Unbounded nodes have no local state. They
  do not erase child cooldown history. Errors propagate unchanged.
- `breeze_tick` leaves its output status unchanged on error. Same-instance
  reentry is rejected; destroy from a callback on that busy instance is ignored.
  Callbacks must return normally. The busy flag is not a synchronization
  primitive. Independent instances can share immutable definitions if the
  application manages shared data and lifetimes safely.

See OWNED_PARAMETERS.md, STANDARD_BEHAVIORS.md, TIMEOUTS.md, COOLDOWNS.md,
UNBOUNDED_REPETITION.md and ADVANCED_GUARD.md for examples and detail.

## Release gates

- [ ] Final GCC and Clang four-repetition comparison reviewed.
- [ ] All Release and ASan/UBSan gates pass (12 baseline and 19 candidate
  targets per configuration on Linux GCC/Clang non-LTO).
- [ ] Candidate strict standalone build and LTO test suite where supported.
  LTO excludes Linux allocator-wrapper test (18 candidate targets).
- [ ] Review shared-definition memory increase from owned-parameter metadata;
  legacy instance layout unchanged. Owned allocations occur at construction.
- [ ] Document measured new behavior costs and advanced population results.
- [ ] Review license attribution, README, API documentation and clean Git status.
- [ ] Decide release version and tag only after acceptance. Public header and
  root CMake currently declare 0.1.0; this package changes neither.

Windows/MSVC, ARM64 and other platform claims require separate verification.
