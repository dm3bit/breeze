# BT7.4a — Cancellation baseline

This Linux development-only benchmark measures the existing cancellation implementation before any optimization. No production changes are needed. It uses the public tick and abort APIs; private tree metadata is read only for reporting and validating the target subtree layout.

## Workloads

Width is the number of leaves, not total nodes. The default widths are 16, 128, 1024, 4096.

| Workload | Structure | Target nodes | Stateful nodes | Active actions when primed |
|---|---|---:|---:|---:|
| conditions | Memory sequence: width-1 successful conditions, one running action | width+1 | 2 | 1 |
| actions | Memory selector: width running-capable actions, only first visited | width+1 | width+1 | 1 |
| parallel_sparse | Parallel ALL: one running action, width-1 successful actions cached | width+1 | width+1 | 1 |
| parallel_dense | Parallel ALL: width running actions | width+1 | width+1 | width |
| nested | Eight nested memory selectors, one running action and inactive siblings distributed across levels | width+8 | width+8 | 1 |

Modes:
- `abort_idle`: explicit abort of an already-reset instance; no active actions. This is not a measurement of destruction or exclusively never-ticked instances.
- `abort_running`: explicit abort of a primed running instance.
- `preempt`: tick a reactive selector after enabling its higher priority replacement branch. The target is the previously running lower priority subtree. Includes guard evaluation, replacement activation/tick, target cancellation and parent bookkeeping, not just cancellation. The wrapper adds four nodes outside the target range; state_bytes includes that wrapper. Replacement cleanup is untimed.

Callbacks use per-instance contexts and validate the abort reason, declaration order (IDs 0..active-1), and replacement activation before target cancellation. After timing, every instance's abort count is validated. The first instance is also checked for repeated abort and reactivation in every batch. Callback validation and status checks within the timed loop are intentional and remain identical between variants. A sparse Parallel uses successful actions without exit callbacks; dense and running actions have abort callbacks. This is a benchmark of a warmed shared definition, not a cold-cache test.

## Timing

One allocation per fixture instance outside timing. One warm-up batch and seven measured batches per process. A batch prepares each instance, measures one abort or preemption tick per instance using CLOCK_MONOTONIC, then verifies and resets the fixture outside timing. Default counts for widths 16, 128, 1024, 4096 are 4096, 4096, 1024, 256 respectively. Counts may be overridden for comparison, but keep them fixed between implementations. Three independent processes by default; median of batch medians; report range/median spread within and between processes. A spread over 10% within any process or 5% between processes flags NOISY. These are heuristics, not confidence intervals. No timer subtraction, no actual game callback workload, no parallel threading.

## Run

```sh
python3 scripts/run_cancel.py --cpu 0 --cc gcc
python3 scripts/run_cancel.py --cpu 0 --cc clang
# Short smoke run: 10 cases
python3 scripts/run_cancel.py --cpu 0 --cc gcc --widths 4096 --modes abort_running preempt --repeats 1
```

60 cases per compiler, 180 measured processes by default. Preserve the resulting directories `benchmark-results/bt74a-*` including manifests, metadata, compile commands, summaries and raw CSV/log/exit files. The build subdirectory may be excluded from the shared archive. `--analyze DIRECTORY` regenerates the summary. `--count`, `--widths`, `--modes`, `--workloads`, `--repeats` and `--timeout` are optional controls. The script depends on the BT7.2 run_agents.py helpers and existing CMake benchmark setup (including vendor ubench header). It does not modify CPU power settings.

Interpretation: compare the stateless-heavy and stateful-heavy slopes, sparse versus dense parallel, and nested versus flat selectors. Do not subtract preemption and explicit abort timings to isolate an exact dispatch cost: the layouts and work differ. A stateful-node index should help stateless-heavy trees; it cannot skip inactive stateful nodes by itself. Preserve these inputs for the future candidate comparison.
