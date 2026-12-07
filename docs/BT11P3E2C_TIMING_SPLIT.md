# BT11P.3e.2c — Aggressive execution-state separation

Experimental only. Extract into the repository containing the accepted BT11P.3e.2a and BT11P.3e.2b packages. No original files are changed.

V9b moves the cooldown timestamp pair alongside the three timeout pairs. V9c additionally moves both typed standard wait payloads. Both preserve all flags, cursors, timestamps, callbacks and cancellation semantics. The new executor is compiled with `BT11P3E2C_LAYOUT=2` or `=3`. The primary region is explicitly aligned to 8 bytes so V9c retains the planned 32-byte state, including padding. The secondary state is eagerly allocated and referenced via the same typed pointer as V9a. The existing external storage interface is reused, with its disjoint-region and alignment checks. Do not pass specialized instances to generic Breeze instance APIs.

| Variant | Header | Primary state | Secondary state | Primary instance | Context | Total linear |
|---|---:|---:|---:|---:|---:|---:|---:|
| V6b |32|160|0|192|120|312|
| V9r |40|160|0|200|120|320|
| V9a |40|112|48|152|120|320|
| V9b |40|96|64|136|120|320|
| V9c |40|32|128|72|120|320|

Trace adds 16 bytes to the header. Indexed traversal adds an 8-byte index per agent. The fixed guard counter bound is unchanged: zero initial counters, 256 warm-up ticks, <=65,000 measured ticks and at most one final increment per counter. This is not an unrestricted 16-bit lifetime counter contract.

The copied population harness replaces the inherited minimum instance size guard with validation of the aggregate state size; this is required for V9c. No prefetching. The same timed loop and workload are used for all variants. Separate executables can differ in generated code. The matched-header control isolates the header footprint but not secondary pointer dereferences.

## Commands

```
python3 scripts/run_bt11p3e2c.py --cpu 0 --cc gcc --quick --repeats 1 --no-counters
python3 scripts/run_bt11p3e2c.py --cpu 0 --cc gcc
python3 scripts/run_bt11p3e2c.py --cpu 0 --cc clang
python3 scripts/run_bt11p3e2c.py --cpu 0 --cc clang --sanitizers --verify-only
```

Default 100,000 agents, 5 layouts x 2 phase assignments x 3 traversal orders, 5 timing repetitions (150), 3 counter repetitions (90), 240 processes per compiler after correctness checks. Five repetitions rotate each layout through every within-pair position. Use `--repeats 3` for a shorter run, `--counts 10000 100000` for additional sizes. Output raw.csv, summary.csv (all ten pairwise ratios), counters.csv, counter_summary.csv, metadata.json and logs. Inspect counter logs for unavailable events; incomplete counters must not be treated as zeros. Compare V9b/V9c against V9a, V9r and V6b. Do not select a layout from cache misses alone.

## Local verification

Both candidates passed the inherited heap differential and external-slot checker in GCC and Clang O2 with trace off/on, and Clang ASan/UBSan trace off/on (24 completed checker runs). Existing matching production libraries were reused for these targeted checks. Each checker reports 32,768 paired main ticks, plus targeted cases. 24 release and 12 sanitized candidate population runs at 257 agents passed, with matched semantic digests. The GCC runner additionally built all five variants at O3 and passed ten trace-off checker runs, then timed out during trace-enabled builds. Its measurement/reporting function was invoked separately on the five freshly compiled O3 binaries for 30 quick runs (1,000 agents); checksums and report generation passed. No local counter results or controlled repeated timing claims. Full default runner and full all-layout sanitizer matrix remain to be executed by the user. Local logs include both targeted and partial runner outputs; an empty compile log indicates no compiler diagnostic, not standalone proof of success.
