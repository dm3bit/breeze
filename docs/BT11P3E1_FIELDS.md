# BT11P.3e.1 — Field-access profiling

This is a diagnostic experiment, not a throughput benchmark. No production or previous experimental files are modified. The fixed guard, compact instance, narrow/full-width context and preconstructed independent populations are inherited from BT11P.3d.2. Software prefetching is disabled.

## Run

Requires Python 3, CMake and Clang with opaque-pointer LLVM IR (verified with Clang 17, 64-bit x86 Linux). The runner instruments textual unoptimized LLVM IR and rejects unsupported operation forms. GCC is not an instrumentation backend for this experiment.

```sh
python3 scripts/run_bt11p3e1.py --cc clang --cpu 0
python3 scripts/run_bt11p3e1.py --cc clang --cpu 0 --layout original
```

Defaults: 1,024 agents, 256 warm-up sweeps (uncollected), 256 collected sweeps. For a smaller diagnostic use `--count 129 --sweeps 128`. For increased coverage use `--count 4096 --sweeps 512`. Keep the existing 65,000 measured-sweep bound. A CPU affinity argument is optional. Each invocation runs two initial phase assignments (historical correlated and multiplicative-hash decorrelated) and sequential/shuffled traversal, each with instrumented and noninstrumented control binaries. The second assignment is deterministic and does not create new behavior distributions; both span the same scripted phases. No speed comparisons are valid for these binaries.

## Method

The runner generates a private driver from the fingerprinted prefetch benchmark, registers the current instance and context at each collected visit, and instruments the four experimental translation units at Clang `-O0`. Hooks are inserted before scalar LLVM loads/stores and memory copy/set/move intrinsics. The separately compiled collector maps addresses to fields described by compiler `offsetof`/`sizeof` metadata. Only accesses to the currently registered objects are counted. Tree descriptors, stack, order indices, allocation, warm-up, checksums and other external memory are excluded. Each scalar or bulk operation contributes one read or write to every named field it overlaps; padding outside named fields is ignored. The six timing payloads are measured as aggregate objects, not individual timestamp members. The 93 field entries include per-node cursor/action/timeout flags and per-action diagnostics. Array counter indices 0..8 correspond to PATH, MOVE, PATROL_DONE, RETREAT, SPECIAL_START, SPECIAL_DONE, NORMAL, SEARCH, IDLE.

Phases: `input` (simulation update), `tick` (executor plus the existing per-visit validation, excluding cancellation range), `cancel` (inside abort_range during a root tick, including callback work), `finalize` (explicit end-of-run cancellation), and `all_tick` (union of input/tick/cancel). The first three share the denominator of all collected root visits; finalize uses the number of agents. Touch percentages are per-visit unions, not sums. Group reports include overlapping categories intentionally. The header byte count excludes padding and reserved bytes. The diagnostics group includes the lifecycle-error flag (checked on every tick); the action diagnostics group excludes it. Timing groups include the full typed payload sizes including internal padding.

This approach captures unoptimized IR operations, not language-level abstract operations, actual optimized retired loads/stores, physical cache-line accesses, or a memory traffic measurement. Aggregate copies are counted once per overlapping field per direction. Optimized machine code can eliminate/combine operations. Calls in the experimental TUs are covered, including the canonical tree's cancellation callbacks. The linked production library is not instrumented; its shared-definition operations are out of scope. No timing or hardware-counter acceptance should use these instrumented binaries. The inherited `result` line contains incidental elapsed time solely for compatibility with the old harness, not an interpretable performance result.

## Verification and output

The runner checks prior source fingerprints, semantic checksums (status, application, destruction) across both instrumented and optimized uninstrumented controls and both traversal orders for each workload, exact visit counts, known header and clock-update counts, and identical access profiles across traversal orders. It also rejects impossible touch counts. It writes `verification.txt` only after all checks pass. Outputs include field and `-groups.csv` reports, raw logs, generated driver, original/instrumented IR, compiler/source audit in `metadata.json`, and build logs. The control CSVs are expected to contain zero access counts; they are not profiles. Retain the profile CSVs, metadata, verification and logs when sharing results. Classification thresholds: hot >=50%, warm >=10% and <50%, cold >0% and <10%, untouched =0%. These thresholds are exploratory and do not establish an optimal physical split.

The two layout runs should also agree on normalized counts and semantic checksums for each phase assignment, ignoring offsets and byte widths. The checked local runs do so. Aggregate profile counts are order invariant for independent agents, so this is not a branch-prediction or cache locality experiment. The same phase frequencies cannot be extrapolated to arbitrary trees, invalid-clock tests, other agent mixes, different action implementations or live game simulations. Untouched fields remain semantically required unless separately proven otherwise. Trace and sanitizer builds are not part of this increment. No new production ABI is proposed.
