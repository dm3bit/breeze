# Maintained benchmarks

These fixtures measure the current production library. Historical BT7–BT11P
experimental implementations and their old fingerprinted runners were retired
at the pre-BT13 cleanup checkpoint. Restore them from the pre-cleanup checkout
(or the retired research archive) only for historical reproduction.

## Build

```sh
cmake -S . -B build/benchmarks -DCMAKE_BUILD_TYPE=Release \
    -DBREEZE_BUILD_TESTS=OFF -DBREEZE_BUILD_EXAMPLES=OFF \
    -DBREEZE_BUILD_BENCHMARKS=ON
cmake --build build/benchmarks --parallel
./build/benchmarks/benchmarks/bench_runtime
```

| Executable | What it measures |
|---|---|
| `bench_runtime`, `bench_memory`, `bench_reactive`, `bench_parallel` | Focused interpreter/composite execution costs |
| `bench_agents` | Ordinary multi-agent workloads and traversal order |
| `bench_std` | Random wait and timed timeout cycles |
| `bench_observe` | Inspection, naming, visualization and related construction |
| `bench_trace_agents` | Advanced guard execution, with optional trace sinks |
| `bench_compose` | Definition build/append costs, owned parameters and reuse |
| `bench_storage_agents` | Default, custom and external instance storage |
| `bench_arena_build` | Heap versus arena definition construction |
| `bench_alloc`, `bench_cancel` | Linux phased allocation/RSS and cancellation measurements |
| `bench_storage_lifecycle` | Linux instance creation, destruction and churn by storage mode |

Run a focused microbenchmark rather than the complete suite unless a change
actually warrants a larger comparison. `bash scripts/run_benchmarks.sh` runs
the four primary interpreter suites, records compiler/build metadata and
retains CSV output. Set `BREEZE_BENCH_REPEATS=1` for a smoke run only.
Historical BT4 CSVs are no longer mandatory. If reproducing the old comparison,
set `BREEZE_BENCH_BASELINE_DIR` to the archived CSV directory explicitly.

The following Linux examples illustrate additional benchmark inputs:

```sh
BREEZE_BENCH_STORAGE=external ./build/benchmarks/benchmarks/bench_storage_agents advanced 1000 sequential
BREEZE_BENCH_STORAGE=custom ./build/benchmarks/benchmarks/bench_storage_lifecycle churn action 1000
```

For `bench_trace_agents`, use the same `advanced COUNT sequential|shuffled`
arguments. In a trace-enabled build, `BREEZE_BENCH_TRACE=none|one|all` chooses
sink attachment. In a trace-disabled build no trace sink is attached.

## Population and regression runners (Linux)

These build their own inputs with explicit flags and record source fingerprints.
Run from the root, choose available logical CPUs, and keep machine conditions
consistent. `--help` describes each runner's options.

| Runner | Purpose |
|---|---|
| `run_bt11i2.py` | Frozen ordinary GuardAI baseline/candidate comparison, including layout and semantic digests |
| `run_bt11i4.py` | Scalar, batch and external worker-pool execution |
| `run_bt11i5.py` | Static/dynamic production scheduler versus accepted research references |
| `run_bt11i6.py` | Production sleep/wake versus accepted research reference |
| `run_bt11i7.py` | Combined ordinary-tree execution and scheduler acceptance |
| `run_bt12_6.py` | Combined advanced-selector NPC acceptance |
| `run_agents.py`, `run_alloc.py`, `run_cancel.py` | Focused historical-format production workload runners |

The `bt11p*` files remaining here have a specific dependency: the frozen
GuardAI model and scheduling reference code required by the runners, and the
external worker pool used for parallel execution. They are not alternative
production runtimes and are not linked into the library or its tests. Keep
frozen regression inputs unchanged unless deliberately establishing a new
benchmark protocol. `bt11p4_4_pool_check` is an explicit Linux helper check,
not part of production CTest.

```sh
python3 scripts/run_bt11i2.py --baseline ../breeze-baseline --cc gcc --cpu 0 --frames 60
python3 scripts/run_bt11i7.py --cc gcc --cpus 0,2,4,6 --verify-only
python3 scripts/run_bt12_6.py --cc clang --cpus 0,2,4,6 --verify-only --sanitizers
```

A passing semantic comparison does not prove equal timing. Report elapsed
latency and aggregate CPU time separately, record tail variation and avoid
attributing differences between distinct trees solely to the interpreter.
See [the performance guide](../docs/PERFORMANCE.md).
