# BT11P.5.3c.2a — Efficient recovery correctness

Experimental only. The strict scheduler, reference recovery implementation,
phase policies, production library and public API are unchanged. This milestone
validates semantics; no timing or speedup claims are made.

## Contract

See BT11P5_3C1_RECOVERY_REFERENCE.md. The grouped collector must produce the
same ordered indices and all eight statistics as the reference for the same
immutable slots, lateness, frames and budgets. Pending membership and oldest
pending nominal deadlines also agree. An arrival counts once per agent per
collection even if multiple nominal deadlines were missed. Coalescing never
refreshes the pending age. The budget is soft; mandatory work takes precedence.
UINT64_MAX drains pending work. Collection commits execution; no acknowledgement
or rollback protocol is introduced.

## Representation

`bt53_recovery_grouped_t` owns the existing BT52 grouped scheduler and three
arrays: 64-bit oldest deadlines, byte pending flags, and a 32-bit agent-index
minimum heap. It borrows immutable slots and lateness for its lifetime. The
heap contains exactly one entry per pending agent, and its key is mathematical
(oldest + lateness, oldest, index). The first component is compared with a carry
bit and a low 64-bit word, not saturation. This preserves ordering even beyond
UINT64_MAX. No reverse heap-position map is needed: pending keys never change,
and removal is always from the root. Only pending entries have valid oldest
values. A fresh or destroyed object may be initialized; destroy is idempotent.
Initialization failure leaves the destination unchanged. The population limit
is UINT32_MAX (or lower if allocations cannot be represented/satisfied).
Collection is single-threaded, allocation-free, and uses non-overlapping inputs,
output and stats. Capacity must be >= population count even for empty results.

The existing refined ordered collector detects arrivals into the caller's due
buffer. When no backlog exists and arrivals fit within budget, or this is a
backlog-free terminal collection, it returns that list directly. Consecutive
arrivals have age zero. Other arrivals compute their first missed nominal
frame, not their most recent nominal frame. Statistics are still calculated
on this path; it does not access pending arrays or perform heap operations.

Otherwise, insert newly pending arrivals, ignoring already pending arrivals
except for the coalescing count. Admit mandatory entries and then optional
entries by priority until the budget is exhausted; the terminal frame drains
all entries. All arrivals are processed before the output buffer is overwritten.
Sort admitted indices using allocation-free in-place heapsort, or generate
0..N-1 if all agents were admitted. This preserves ascending callback order.
Rejected collections are validated before any writes or arrival-state advance.

## Complexity and limitations

With A arrivals, E executions, P outstanding pending entries (including new
arrivals), and the existing BT52 selection/merge cost S, the backlog-free path
costs O(S + A). The general path costs O(S + (A + E) log(P+1) + E log(E+1)),
with no full population scan. The output sort is skipped for full admission.
The heap can still be costly during large interruptions; this is deliberately
not assumed to be a performance improvement until BT11P.5.3c.2b. In particular,
mandatory arrivals on the slow path are also inserted into the heap. A future
experiment may bypass that work or replace the heap with grouped deadline
queues. No adaptive order switching, weighted budgets, wall-clock budgets,
frequency changes or recovery grace period is implemented.

Requested dynamic storage for 100k mixed agents (assuming the usual x86-64
sizes): 400828 bytes for grouped arrival arrays, 800000 oldest, 100000 flags,
400000 heap = 1700828 owned array bytes. Borrowed slots/lateness add 1200000
bytes and the caller output adds 800000 bytes. Total 3700828 bytes excluding
scheduler structs, allocator overhead and construction workspace. The grouped
arrival constructor temporarily allocates sorting records (1200000 bytes),
plus possible library qsort workspace. No construction allocation failure
injection has been performed. No measured stack/RSS or timings are claimed.

## Verification

The existing reference check remains unchanged and runs independently. The new
check reuses its fixture matrix and frame-by-frame oracle: 158400 collections,
checking exact ordered indices, all statistics, pending membership, oldest
pending deadlines and heap uniqueness. Additional comparisons cover invalid
calls, sparse UINT32_MAX periods, overflowed mathematical deadlines, terminal
drain and empty populations. The 100k population report compares both collectors
on all 360 collections, including every pending agent state, and compares its
CSV byte-for-byte with the independent reference report. Report checks run
under sanitizers as well as Release. Fingerprints cover all tested sources.

From the repository root:

```sh
python3 scripts/run_bt11p5_3c2a.py --cc gcc --verify-only --sanitizers
python3 scripts/run_bt11p5_3c2a.py --cc gcc --cpu 0
```

Optional Clang verification: `python3 scripts/run_bt11p5_3c2a.py --cc clang --verify-only`.
The runner retains the earlier checks and metadata, and emits `recovery.csv`,
`reference-recovery.csv`, `grouped-recovery-check.log`, and (in report mode)
`summary.csv`. CPU affinity is optional for correctness. No power profile
requirement. Acceptance requires exact differential and report equivalence,
including sanitizer checks. Performance and memory benchmarking are deferred.
