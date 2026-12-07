# BT11P.2c — Constant execution-state offsets

Experimental only; production library and ABI unchanged. The benchmark compares V0 `advanced`, V1 `specialized`, V2a `callbacks`, V2b `constants`, and V2c `offsets` in one executable. V2c duplicates the V2b execution path but supplies compile-time state and application-payload offsets. No compact-state representation, callback changes, input changes, scheduling changes, or allocator changes are included. Cancellation and reset remain generic. The control bodies are retained from BT11P.2b in a separately named experimental translation unit; do not link both bt11p2b.c and bt11p2c.c into the same executable (their control symbols overlap). Earlier runner files are not replaced by this package; shared dependencies are byte-identical.

## Layout contract

The finalized canonical guard has 32 nodes, 25 stateful nodes, 226 state bytes and alignment 8 on the tested x86-64 ABI. The V2c compatibility check first invokes the V2b full configuration check and then validates each embedded offset and each action payload offset, including absent-state sentinels. User state is present at node 16 (88) and node 29 (192). This table was measured from the canonical finalized definition, not inferred from source struct field ordering. Incompatible layouts must be rejected before executing V2c; there is no per-tick validation or fallback. The table is deliberately ABI-specific and rejects other layouts. A future production code generator should derive offsets from its finalized layout and share the implementation templates instead of duplicating executors.

| Node | State offset | User state offset (if any) |
|---:|---:|---:|
| 0 | 0 | — |
| 1 | 4 | — |
| 3 | 8 | — |
| 4 | 32 | — |
| 5 | 36 | — |
| 7 | 40 | — |
| 8 | 48 | — |
| 9 | 72 | — |
| 11 | 76 | — |
| 12 | 77 | — |
| 13 | 78 | — |
| 14 | 80 | — |
| 15 | 84 | — |
| 16 | 85 | 88 |
| 17 | 120 | — |
| 19 | 128 | — |
| 21 | 152 | — |
| 23 | 156 | — |
| 24 | 160 | — |
| 26 | 184 | — |
| 27 | 185 | — |
| 28 | 186 | — |
| 29 | 187 | 192 |
| 30 | 224 | — |
| 31 | 225 | — |

All remaining nodes have the invalid state-offset sentinel. V2c's specialized execution bodies have no node-descriptor state-offset loads; generic cancellation, inspection and reset still use the original layout. No change to memory footprint is expected.

## Run

```sh
python3 scripts/run_bt11p2c.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p2c.py --cpu 0 --cc gcc
python3 scripts/run_bt11p2c.py --cpu 0 --cc clang
```

Run separately with the same power profile and affinity. The runner records governor, EPP and turbo state where exposed. Default: 120 timing processes (5 variants × 3 counts × 2 orders × 4 repetitions), 10 counter processes at the largest count. `--counts 100000` reduces this to 40 timing processes plus 10 counter attempts. `--no-counters` disables counters; `--analyze PATH` regenerates reports. The primary comparison is `offsets/constants`; `offsets/advanced` measures cumulative specialization. Compare same-run variants, not historical medians under different power profiles. Instruction count, cycles, IPC, cache/TLB misses and entry symbol size are key diagnostics. No hardware counter numbers were obtained locally.

The runner checks production and benchmark fingerprints, compiles with strict C17 warnings as errors, runs four differential comparisons against generic execution with and without tracing, validates configuration rejection and both node and payload offset mismatch rejection, then runs matched benchmark cases. Every differential comparison performs 32,768 paired ticks. The inherited checks include invalid clocks, lifecycle counters, reset, inspection and ordered traces; opaque standard-action payload bytes and injected invalid callback statuses remain outside direct coverage. Benchmark checksums and layouts must match. Timing classifications retain the 5% spread threshold; single repetition results are SMOKE.

## Local verification

GCC 14.2 and Clang 17 Release, trace off/on: all four candidate comparisons passed per configuration (524,288 paired ticks total). The same check passed with ASan/UBSan and leak detection on both compilers, trace off/on, using existing fingerprint-matched BT11 Debug sanitizer libraries and instrumented checker/executors (another 524,288 paired ticks). GCC 100,000-agent smoke and Clang 1,000-agent quick smoke completed all ten timing cases each. GCC large smoke was interrupted and resumed with the same executable, affinity and manifest for the two missing cases; do not interpret the results as controlled measurements. Hardware counters disabled locally. No fresh full production CTest matrix, exact user compiler verification, multi-archetype instruction-cache test, or non-x86 ABI verification was performed. The prior accepted production source remains untouched.
