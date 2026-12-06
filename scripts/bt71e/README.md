# BT7.1e — selective inlining

Run from the repository root, with the original BT5/BT6 runtime and initialized Unity/ubench submodules. No production sources are modified. All variants are independent patches against V0, not cumulative patches.

```
python3 scripts/run_selective_inlining.py --cpu 0 --cc gcc
python3 scripts/run_selective_inlining.py --cpu 0 --cc clang
```

Use `--output PATH` for explicit distinct result directories. Default: `benchmark-results/bt71e-YYYYMMDD-HHMMSS` (must not already exist).

Variants: v0 unchanged, v1 all four functions noinline, v4 memory only, v5 reactive only, v6 parallel only, v7 repetition only, v8 parallel + repetition.

The default focused run measures four runtime cases, memory.sequence_64, memory.resume_after_64, memory.nested_16, reactive.sequence_64, reactive.nested_16 and parallel.running_64. Exact ubench filters select individual workloads without changing benchmark sources. Each case is a separate process; compare within this experiment, not directly to suite-level timings. One warmup and three measured rounds, rotated variant ordering, 4096 operations per sample. Correctness gates: Release and sanitizer CTest for each variant (including the guard example). All benchmark data, disassembly, manifests and logs are retained. Noisy or incomplete results cause a nonzero final exit status but reports are still written. The thresholds are investigation criteria, not significance tests.

To verify a selected candidate against the control using all 24 cases, e.g. if v8 is selected:

```
python3 scripts/run_selective_inlining.py --cpu 0 --cc gcc --full --variants v0 v8
python3 scripts/run_selective_inlining.py --cpu 0 --cc clang --full --variants v0 v8
```

Other options: `--build-only`, `--suite runtime`, `--repeats 1` (smoke only), `--skip-tests` (diagnostic only), `--analyze PATH`. Archive results excluding `build/` if desired. Do not adopt a patch until full acceptance. Attributes are experimental, compiler-specific and do not change the public API. No changes to stack protection or global inlining flags.
