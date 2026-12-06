# BT7.4d.3 — Focused performance acceptance

Prerequisite: BT7.4d.2 (V3) applied, existing BT7.2 `scripts/run_agents.py` and BT7.4a `scripts/run_cancel.py`, initialized Unity and ubench vendors, Linux, Python 3, CMake, Git, GCC/Clang. Extract this archive at the repository root. No production files are overwritten.

```sh
python3 scripts/run_cancel_refinement.py --cpu 0 --cc gcc
python3 scripts/run_cancel_refinement.py --cpu 0 --cc clang
```

The runner copies V3 into an isolated snapshot and reverses the original three patches in reverse order to obtain V2, V1 and V0. Each reverse uses its own temporary Git root, verifies patch applicability and exact changed-file sets, and records source/patch hashes. It does not switch branches or modify tracked production files. All four variants preserve BT7.1f. If reverse application fails, inspect the corresponding reverse-check/reverse log; do not bypass the check.

Default: cancellation at widths 16 and 4096, all five workloads and three modes; all 24 runtime microbenchmarks; six multi-agent cases (running/reactive/guard, sequential/shuffled, 10000 agents). Four rounds use a balanced four-treatment order, all variants adjacent within a case, with rotated/reversed case order. For each case, all variants occupy each position once. Cancellation batches match BT7.4c (multiplier 4). Release, no LTO; independent Release and ASan/UBSan CTest gates before measurement. No extra process-level warm-up; existing benchmark-specific warm-up is unchanged.

```sh
# Short diagnostic (not acceptance)
python3 scripts/run_cancel_refinement.py --cpu 0 --cc gcc --groups cancel --widths 16 --repeats 1
# Focus on module isolation only
python3 scripts/run_cancel_refinement.py --cpu 0 --cc gcc --variants v2 v3 --groups runtime agents
# Correctness and compilation only
python3 scripts/run_cancel_refinement.py --cpu 0 --cc clang --build-only
# Reanalysis
python3 scripts/run_cancel_refinement.py --analyze benchmark-results/bt74d3-YYYYMMDD-HHMMSS-XXXXXX
```

Summary CSV/TXT combined and per pair: V0/V1, V0/V2, V0/V3, V1/V2, V2/V3. These are five views of the same observations, not independent experiments. Paired delta is median(candidate/base)-1, negative is faster. Thresholds: paired and between-process spread 5%, max within-process spread 10%, ubench CI 2.5%, material difference 10%. Noisy results remain visible, and fewer than three rounds or skipped test gates are SMOKE. Missing/malformed results or mismatched fixtures are errors. Stable regressions are reported, not automatic process failures. Test or build failures stop execution. No allocation benchmark is repeated in this stage.

For review, retain metadata, manifest, order, all CSV/log/exit files, summaries, CTest logs, compile commands, object disassembly and symbols. Large build and source directories can be omitted from the shared results archive. The complete default performance matrix has not been executed in the authoring environment; local acceptance is still required.
