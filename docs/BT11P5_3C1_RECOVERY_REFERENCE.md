# BT11P.5.3c.1 — Recovery reference and semantics

Experimental only. The strict BT11P.5.1 and grouped BT11P.5.2 schedulers and the production library are unchanged. This milestone defines a deterministic oracle for a future efficient pending-work representation; it does not establish wall-clock performance.

## Contract

- Each immutable slot supplies its nominal period and phase; a separate immutable `uint32_t` specifies permitted lateness in frames. Arbitrary valid positive `uint32_t` periods are supported, not just the four workload periods.
- The first collection considers nominal deadlines from frame zero through the requested frame. Subsequent collections consider deadlines in `(last_frame, frame]`. Only strictly increasing absolute frame numbers are accepted.
- Each agent has at most one outstanding evaluation. When an agent is newly pending, retain its **oldest** nominal deadline. New arrivals while pending coalesce without refreshing that deadline. Multiple arrivals within one interval also coalesce. Executing clears the pending state, but does not change period or phase. A subsequent arrival can create a new pending evaluation even if it is close to the previous execution.
- At each collection, pending work with `frame - oldest >= lateness` is mandatory. Work exactly at its limit is on time; work beyond its limit is late. Mandatory work is never dropped or deferred to satisfy the budget. `UINT64_MAX` is terminal and drains all pending work; no wrapping or further collection is supported. This terminal flush is a reference-policy decision, and may exceed the budget without being a lateness violation.
- The evaluation-count budget is soft: execute all mandatory work, then as much optional work as fits. Optional admission priority is earliest absolute latest-permitted frame, then oldest nominal deadline, then ascending agent index. Implement the first key via remaining slack (rather than adding potentially overflowing timestamps). No aging reset or indefinite postponement is permitted: on consecutive collections every pending request is served by its limit, including under overload. Skipped collection calls can make compliance impossible.
- Priority determines admission, not callback order. Return selected indices exactly once in ascending order. Collection commits selection as execution; the caller must execute every returned index once before the next call. No rollback or failure acknowledgement yet.
- Zero budget is valid (mandatory only). Population-size-or-larger budget produces the same due-index sequence as the strict scheduler from initialization; zero lateness also produces the same due sequence regardless of budget. A previous deferred backlog can make later sequences differ even if the budget is increased.
- `stats.violations` counts selected agents whose oldest pending deadline is already beyond tolerance at this collection, not every individual missed nominal deadline. `arrivals` counts agents with one or more new deadlines in this interval; `coalesced` counts those agents that were already pending. `deferred` is the outstanding backlog after collection. Accounting: `previous_deferred + arrivals - coalesced = executed + deferred`. `budget_excess` counts executions above the configured budget; `max_age` is the maximum executed age, zero when nothing executes.
- Invalid initialization/collection leaves state and output unchanged. Workspace and output capacities must cover the population even for an empty due set; for empty populations null arrays are allowed. All arrays/outputs must not alias. Successful initialization resets the reference. Absolute frame arithmetic does not overflow; deadline selection is constant-time per agent even for very large jumps.

## Representation and limitations

The reference borrows the slots, lateness limits and caller-owned state and candidate workspace. On a conventional x86-64 ABI these require 8, 4, 16 and 24 bytes per agent respectively, plus an 8-byte output index. No explicit or implicit heap allocation is performed by the collector: partial optional selection uses an in-place heapsort of candidates. The scan is O(N); partial optional selection is O(M log M), M = optional candidates, with no sorting if all or none are admitted. There are no wall-clock budgets, weighted budgets, multithreading, dynamic membership or callback timing changes. The candidate workspace is not a proposed production layout.

## Verification and reproduction

The runner preserves the existing reference, grouped, phase and weighted suites and fingerprints. The new independent small-population oracle advances nominal frames one by one and uses repeated linear priority selection with absolute deadlines on bounded frame numbers. It compares exact ordered outputs, persistent pending state and all counters in 158,400 collections. Separate boundary cases exercise invalid requests, late initial frames, overlapping pending arrivals, zero budget, empty population and near-`UINT64_MAX` arithmetic/terminal behavior. Zero lateness and unlimited-budget cases are compared with the unchanged strict scheduler.

```sh
python3 scripts/run_bt11p5_3c1.py --cc gcc --verify-only --sanitizers
python3 scripts/run_bt11p5_3c1.py --cc gcc --cpu 0
```

The second command also emits `recovery.csv` and `summary.csv`: 90 collections for each of four budgets, using the accepted 100,000-agent balanced mixed population, lateness limits 0/1/3/10 frames for periods 1/2/6/30, a five-frame advance after frame 29 and a 31-frame advance after frame 63. The budgets 19,167, 25,000, 40,000 and 100,000 are illustrative evaluation counts, not calibrated wall-clock limits. The runner verifies backlog accounting and unlimited-budget due counts. These are deterministic scheduling statistics, not execution-time measurements. In particular, a large jump can make most work mandatory immediately, and a budget near the steady-state arrival rate may never drain the backlog promptly. A different recovery grace policy would be a semantic change, not an optimization.

Next: BT11P.5.3c.2 should retain this reference as the independent oracle and evaluate an efficient representation with identical semantics before integrating with the generic runtime.
