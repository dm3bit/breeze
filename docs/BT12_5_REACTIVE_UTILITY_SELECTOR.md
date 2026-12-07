# BT12.5 — Reactive Utility Selector and hysteresis

## Contract

Use the existing `breeze_utility_selector_desc_t` with
`BREEZE_COMPOSITE_REACTIVE` and a finite nonnegative `switch_threshold`.
Memory policy still requires zero and retains its BT12.4 semantics.

Every visit captures each direct child's score in declaration order. Finite
positive scores are eligible; nonpositive scores are excluded. NaN/infinity
return `BREEZE_ERROR_INVALID_UTILITY` before any child execution or selection
preemption; normal instance error recovery may abort active actions.

An eligible running child is retained when the best alternative's score minus
its own score is at most the threshold. Equal scores retain the active child,
regardless of declaration order. Without a running child, ties favor the earlier
child. Thresholds use the application's score units; floating-point comparisons
use the represented values, not decimal arithmetic or an implicit epsilon.

A displaced running child is aborted before the replacement begins. The prior
running child is excluded from the fallback heap for that visit, whether it is
retained and then fails or is preempted. Failed replacements are popped once;
previously failed or preempted children may be considered on the next visit.
If no eligible candidate remains, return FAILURE. Scoring is observational;
callback effects are not rolled back, and candidates are not rescored after a
failure or cancellation within the same visit.

## Implementation

Reuse the BT12.4 per-instance utility heap, ranking, cancellation, metadata and
ownership. Capture the running child's score separately while filling the heap
with eligible alternatives; compare against the best alternative before heap
construction. No additional instance state, shared tables or tick allocations.
O(k) scoring and heap construction per reactive visit, O(log k) per fallback,
O(k log k) worst-case exhaustion, excluding subtree and callback costs.

Sleeping preserves the running child; the next actual visit reevaluates scores.
The scheduler neither scores nor cancels children. Existing reactive priority
selector semantics are unchanged. Inspection exposes the policy and running
child; text and DOT label the reactive policy distinctly.

## Verification

GCC Release and Clang Debug with tracing, ASan and UBSan: 43/43 CTest targets in
each configuration. Utility suite: 12 tests (eight existing plus four reactive).
New tests cover exact hysteresis boundary, cancellation before replacement
execution, all-ineligible cancellation, fallback without restarting a preempted
child, equal-score retention, invalid scores and scheduled sleeping/resumption.

Local ordinary GuardAI regression (GCC 14.2, Release, CPU 0, 100k agents,
30 warmup/60 measured frames, three repetitions, 12 runs): all semantic digests
and layout measurements match. Baseline fingerprints match all 34 accepted
BT12.4 candidate hashes. Median mean latency full 5385.245 -> 5453.479 us
(+1.27%); mixed 2016.757 -> 1977.575 us (-1.94%). Guard stride remains 216 B.
This comparison does not execute utility nodes; hardware acceptance pending.
No reactive-specific throughput benchmark or ThreadSanitizer run is claimed.

Use the existing `scripts/run_bt11i2.py` with a frozen BT12.4 checkout and
`--frames 60` for a short regression comparison. BT12.6 will cover cumulative
regression against BT11I.7 and combined advanced-selector workloads.
