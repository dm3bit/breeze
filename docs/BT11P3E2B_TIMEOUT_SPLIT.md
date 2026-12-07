# BT11P.3e.2b — selective timeout storage

Experimental V9a only. Keep V6b (original compact header) and V9r (expanded header) unchanged. V9a uses a 40-byte release header, 112-byte primary state and a separate 48-byte array element containing the three timeout timestamp pairs. Cooldown, waits, cursors and all activation flags remain primary. All timestamps remain double precision. The application context remains the bounded 120-byte representation (maximum 65,000 measured sweeps plus 256 warmup and final cancellation). No prefetching.

The heap-only differential API allocates a single object plus an aligned cold tail; the population API instead accepts two disjoint, aligned, caller-owned regions with stable addresses. `bt11p2d_instance_size()` reports primary bytes for V9a; `bt11p2d_state_size()` reports total execution-state bytes (160). `bt11p3e2b_cold_size()` reports secondary bytes. Do not pass experimental instances to ordinary Breeze APIs or free an external slot with the heap destroy function. The immutable tree is validated before initialization, and both regions must remain live until cancellation/finalization finishes. The secondary pointer is only used for timeout state. A secondary region is allocated eagerly.

Extract this incremental archive over the repository containing BT11P.3e.2a and earlier files. Production code is unchanged.

```
python3 scripts/run_bt11p3e2b.py --cc gcc --cpu 0 --quick --repeats 1 --no-counters
python3 scripts/run_bt11p3e2b.py --cc gcc --cpu 0
python3 scripts/run_bt11p3e2b.py --cc clang --cpu 0
python3 scripts/run_bt11p3e2b.py --cc clang --cpu 0 --sanitizers --verify-only
```

Default: 100k agents, three variants, two phase assignments, three traversals (linear, shuffled, blocks-256), four timing repetitions and three hardware-counter repetitions. 72 timing processes and 54 counter processes per compiler. Separate executables, identical benchmark source and matched controls; code generation and placement can differ. Rotation is not completely balanced over four repetitions. Checksums are compared within matching count, sweeps and phase. `raw.csv` records primary and secondary storage separately, `summary.csv` reports paired ratios for V9r/V6b, V9a/V9r and V9a/V6b, `counters.csv` and `counter_summary.csv` report hardware events. Primary bytes exclude the order array; total bytes include it. Counter availability depends on Linux perf permissions. The profiler's 17.1% secondary-touch upper bound applies only to the earlier synthetic workload, not arbitrary trees.

Local verification: both compilers passed all trace-off release differential and slot checks for the three variants; targeted V9a trace-enabled slot checks at O2 passed under both compilers; Clang trace-off ASan/UBSan slot and six population cases at 257 agents passed using the previously built matching sanitizer library. 36 directly executed quick timing cases (18 per compiler) matched semantic checksums. The combined runner reached trace-enabled builds before its execution limit; the full runner's final reporting path and complete sanitizer matrix were not executed locally. See verification archive. Timings are diagnostic only. No hardware-counter measurements or large-population acceptance yet.
