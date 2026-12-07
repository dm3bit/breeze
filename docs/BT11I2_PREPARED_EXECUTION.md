# BT11I.2 — Prepared execution and practical specialization

Production integration against accepted BT11I.1. The generic C17 interpreter remains authoritative; no generated code, secondary executor, JIT, public API change, new allocation, or instance state representation change.

## Changes

- Pass resolved immutable node descriptors through internal dispatch and helper calls. Composite loops carry child pointers and cache the subtree end pointer; decorators use `node + 1`. Resolve a sibling from its finalized subtree-end index only when advancing. Persistent running-child state, cancellation and trace identities remain preorder indices. No pointers are retained in per-instance state.
- Prepare the sequence/selector continuation status during tree creation, after validation and copying. It lives inside the existing composite definition in the node union (no descriptor-size increase on the tested ABI). Both memory and reactive policies reuse it. Subtree composition goes through normal finalization, which recomputes the value. Public semantic node types and policies are untouched.
- Reuse the action state and user-state addresses already resolved by the action tick path during terminal completion. Cancellation retains the shared completion helper. Active state is cleared before the exit callback; enter/tick/exit ordering, invalid-status recovery, and trace event ordering remain unchanged.

Keep existing GCC complex-path inlining policy. Do not introduce fixed offsets tied to the Guard topology. Offsets and sibling boundaries are already prepared by normal finalization; no extra execution plan is needed here.

## Local verification

28/28 CTest targets pass in GCC Release (trace off/on), Clang Release and Clang Release with tracing, ASan and UBSan. Added targeted coverage of prepared continuation status for both composite types/policies, including appended trees. Existing wide cursor, callback lifecycle, cancellation, composition, allocator, invalid-status, trace, timing, and inspection tests remain applicable. Clang reports an existing missing-final-newline warning in test_breeze.c.

The 64-bit layout probe shows identical state sizes and strides for Guard (216 B stride), condition (32 B), fixed wait (56 B) and eight aligned parallel actions (304 B). Guard context remains 120 B. No additional allocations or per-instance metadata.

## Focused performance comparison

GCC 14.2.0 Release, no LTO or trace, CPU 0 affinity, 100k agents, 30 warmup and 120 measured frames, three repetitions. Container power/load uncontrolled. Median per-run statistics (microseconds):

| Workload | Baseline mean | Candidate mean | Baseline P99 | Candidate P99 |
|---|---:|---:|---:|---:|
| Full | 6037.01 | 5606.19 | 9958.59 | 9686.99 |
| Mixed ordered | 2387.18 | 2146.07 | 3927.66 | 4299.42 |

All six matched pairs improve in mean latency; all 12 benchmark runs match evaluation counts and status, order, application and destruction digests within each workload. Mixed P99 regresses in the aggregate; exceptional latency remains variable. A preliminary 60-frame run also improved all six paired means. These are not controlled user-hardware acceptance results and do not isolate the individual contributions of the three changes.

## Reproduce

Commit accepted BT11I.1 before applying BT11I.2. Create a separate worktree at that commit, not the earlier research tag. Ensure experimental benchmark files are available there (the comparison requires identical benchmark sources). No production files should differ except the four changed private source files after applying the candidate.

```sh
cmake -S . -B build/bt11i2 -DCMAKE_BUILD_TYPE=Release -DBREEZE_BUILD_TESTS=ON
cmake --build build/bt11i2 -j
ctest --test-dir build/bt11i2 --output-on-failure
python3 scripts/run_bt11i2.py --baseline ../breeze-bt11i1-base --cc gcc --cpu 0
```

The runner is the BT11I.1 comparison harness with a separate milestone output prefix. It records hashes, layout, raw and summary statistics, frame samples and checks semantic digests. Default 12 runs. No broader matrix or individual micro-optimization search is planned. Construction latency and non-Guard performance have not been measured separately; correctness spans all existing test suites. If controlled measurements establish a material regression, investigate only the relevant path; otherwise proceed to BT11I.3.
