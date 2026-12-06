# BT7.1d — Dispatch experiments

Linux, Python 3, GCC/Clang, GNU patch, ar, nm, objdump, CMake/CTest, and the existing Unity and ubench submodules. Run from the project root:

    python3 scripts/run_dispatch_experiments.py --cpu 0

V0 uses the local runtime unchanged. V1 marks memory/reactive composite, parallel and repetition helpers `noinline`. V2 moves everything except Action, Condition and Inverter to a separate `noinline` dispatcher. V3 combines V1 and V2. Attributes are diagnostic, not a proposed portable production API. All changes are applied to copied sources only. The exact runtime SHA-256 is checked before experiments. Do not bypass this check if local code has changed.

By default the runner builds all four variants, runs the existing CTest suite and guard example in Release and ASan/UBSan Debug, then interleaves all four existing benchmark suites. A failed correctness gate stops the runner. The same benchmark files and ubench header are copied once for all variants. Batch size must be 4096. `--suite runtime` narrows the measurement, `--repeats 1` is smoke only, `--build-only` skips measurements, `--skip-tests` is diagnostic only, and `--cc clang` selects another compiler. Keep CPU/power settings unchanged between versions. No host settings are modified except the runner's own CPU affinity. `--analyze PATH` regenerates the report from the saved measurements.

Each candidate is compared to V0 within the same round. Reject incomplete suites; flag within-suite confidence >2.5% or failed suite exit, >5% between-run spread for either candidate or V0, and >10% median paired slowdown. These are screening thresholds, not statistical significance tests. An improvement is not sufficient to adopt a candidate if composite benchmarks regress or correctness tests fail. `parallel.activate_abort_64` reports tick plus abort, not tick alone.

Results: benchmark-results/bt71d-*/. Share summary.csv, summary.txt, metadata.json, manifest.json, order.json, raw CSVs/logs/exit files, disassembly/symbol reports and test logs. Exclude build/ if desired. No optimization is installed into src/ by this package.

Local preparation checks: all variants built against the actual ubench header supplied in the BT7.1b result archive using GCC 14.2; all 130 test functions per variant passed under GCC 14.2 and Clang 17 using an assertion-based Unity compatibility shim with ASan/UBSan, as did the guard example. Runtime-only one-repetition smoke run passed on the preparation machine; not a target-machine performance result. Real Unity CTest gate remains to be executed on the user's machine.
