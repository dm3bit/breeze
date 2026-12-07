# BT11I.4 — Batch and parallel execution

## Decision

Production provides synchronous, allocation-free dense-range and indexed batch
execution over caller-owned instance storage. The library owns no population,
worker threads, or job queue. The existing BT11P.4.4 Linux persistent pool is
reused as an external executor in the benchmark, not linked into the core.
This keeps C17 portability and allows SLY/Flecs or another job system to own
thread lifetime and scheduling. A bundled portable pool is deferred.

## Contract

`breeze_batch_storage_t` borrows a base address, stride and slot count. The
application guarantees valid backing storage, correct alignment and initialized
selected slots; holes may exist elsewhere. The descriptor is shareable read-only.
`breeze_tick_range` selects a contiguous range; `breeze_tick_indexed` selects
slots in caller-provided order. Both write one `breeze_batch_result_t` per
selection position. No instance pointers are retained by the library.

Structural argument failures (including out-of-range indices and arithmetic
overflow) return INVALID_ARGUMENT without ticking or writing results. Once a
valid batch starts, every selected instance is visited even when one fails.
The return value then indicates traversal completion; each result carries its
own error and status. On an individual error, the status is FAILURE as a
sentinel, not a behavior-tree outcome. Duplicate indices are legal in serial
execution and tick repeatedly. Parallel callers must ensure disjoint instance
sets and result regions across jobs. Busy flags are not atomic locks. Shared
callback, clock, RNG and tracing state must be safe for concurrent access.
The tree, parameters, selection, descriptor, instances and results must remain
valid until all jobs join. No cross-job callback order is promised.

Example external dispatch: split a dense population into disjoint blocks and
call `breeze_tick_range(&view, first, length, results + first)` from each job.
For scheduler output, split the unique due-index list and call
`breeze_tick_indexed(&view, due + first, length, results + first)` instead.
Join before inspecting results, modifying membership, or destroying instances.
The dense example uses the same API serially, with a block-local result buffer.

## Focused acceptance

Run `python3 scripts/run_bt11i4.py --cpus 0,2,4,6` (choose available distinct
logical CPUs, preferably on distinct physical cores). First CPU is the caller;
remaining CPUs host persistent workers. Default: 100,000 agents, 30 warmup and
120 measured frames, three repetitions, blocks of 256. Dense and fixed 20%
indexed selections compare scalar, serial batch and four-participant batch
execution using the same Guard model and production library. All modes sample
application inputs and write per-agent results inside timed blocks; status
hashing and verification are outside the timed interval. Selection construction,
worker creation and destruction are excluded. The indexed workload is not a
periodic scheduler. No baseline checkout is needed.

Local GCC Release and Clang Debug trace+ASan+UBSan: 39/39 CTest targets passed
in each configuration. Two benchmark runs (60 and 120 measured frames) each
passed all 18 semantic digest comparisons. The full run median mean latency
in microseconds: dense scalar 7885, serial batch 7915, parallel 4080; indexed
scalar 1587, serial batch 1658, parallel 754. Local timing is noisy (including
one 111 ms parallel frame); no tail guarantee or definitive serial-overhead
claim is made. Guard stride remains 216 bytes and context 120 bytes. Results
add 8 bytes per selected agent on this platform, and the indexed selection
uses size_t indices. Caller may allocate results per block rather than per
population if global results are unnecessary.

The benchmark uses independent application contexts and tests parallel
execution through the actual production batch API. It is not a race-detector
run and cannot establish thread safety of arbitrary user callbacks. No new
worker algorithm or topology tuning is included. Dynamic due-list scheduling
and sleep/wake are subsequent milestones.
