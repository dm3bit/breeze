# BT11P.3e.2a — Expanded-header control

This experimental increment adds an unused, null-initialized `void* cold` to the compact instance header, immediately after `memory`. It does not move any state or add a cold-pointer read. The existing constructor and external-slot initializer use designated compound literals, so the added pointer is initialized to null. The existing executor, state, callbacks and lifecycle logic are unchanged; only two static layout assertions differ. The benchmark compiles the control and candidate separately, with the same population-loop source and narrow context. Never link both executor implementations into the same executable: they intentionally export the same symbols.

Release instance size: 192 -> 200 bytes; trace-enabled: 208 -> 216 bytes. Execution state stays 160 bytes, application context stays 120 bytes. V9r controls header footprint and placement, not the cost of actually reading a secondary-state pointer. No production changes.

Run from the repository root:

```
python3 scripts/run_bt11p3e2a.py --cc gcc --cpu 0 --quick --repeats 1 --no-counters
python3 scripts/run_bt11p3e2a.py --cc gcc --cpu 0
python3 scripts/run_bt11p3e2a.py --cc clang --cpu 0
python3 scripts/run_bt11p3e2a.py --cc clang --cpu 0 --sanitizers --verify-only
```

Default: 100,000 agents, 2 layouts, 2 phase distributions, 3 traversal modes (linear, shuffled, blocks-256), 4 timing and 3 counter repetitions. No software prefetching. Phase assignment outside measured sweeps. Each paired run alternates layout order across repetitions; traversal/phase groups are randomized. The workload preserves the 65,000-sweep limit. `raw.csv`, `summary.csv`, `counters.csv`, `metadata.json` and check logs are retained. Counter collection depends on kernel permissions; no events are fabricated if unavailable. Timing classifications use a 5% paired ratio spread. The runner uses the prior `run_bt11p3d2.py` CSV parsing helpers, and the fingerprinted existing benchmark dependencies must be present.

Local verification: both release compilers passed both existing checkers with trace on/off for both layouts. GCC runner completed all 12 quick timings. Clang release binaries completed 12 additional manual quick timings with matching checksums within each phase. The full Clang sanitizer runner exceeded the execution limit; a separate Clang -O0 ASan/UBSan trace-off V9r external-slot checker completed successfully using the newly built instrumented production library. Full sanitizer matrix and large-population measurements remain outstanding. No hardware counters were collected. The two phase assignments change initial phase placement only; they do not represent independent gameplay scenarios. Separate binaries can differ in code placement. No performance conclusion is drawn from single-repetition timings.
