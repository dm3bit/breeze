# BT9.7 — Observability acceptance

## Scope

The accepted BT8 production baseline is BT8.5 with the compact extended
fallback dispatcher selected in BT8.6d. The candidate is BT9.6. No production
source changes are proposed by this package. This is a Linux/GCC/Clang,
non-LTO performance experiment; other platforms and LTO remain separate checks.

## Run

Extract the archive into the repository root after BT9.6. Ensure Unity and
ubench submodules are populated. Run the compilers separately:

```sh
python3 scripts/run_bt97.py --cpu 0 --cc gcc
python3 scripts/run_bt97.py --cpu 0 --cc clang
```

For a diagnostic: `--quick --repeats 1 --count 100`. For correctness, memory
layout and machine-code checks only: `--build-only`. Use `--jobs N` to control
build parallelism; timed processes are serial and pinned to the requested CPU.
The `--analyze PATH` option regenerates the CSV from a complete result directory.

## Variants

| Variant | Source | Trace build | Sink |
|---|---|---|---|
| v0 | Accepted BT8 | Not available | None |
| v1 | BT9.6 | OFF | None |
| v2 | BT9.6 | ON | Detached |
| v3 | Same binary as v2 | ON | All advanced agents |
| v4 | Same binary as v2 | ON | Only agent index 0 |

The runner reverses six original BT9 patches in an isolated snapshot and
checks the exact changed-file sets and production fingerprints of both
implementations. It never modifies repository production files. Documentation
is excluded from reverse application. The three actual build configurations
are tested in Release and Debug with ASan/UBSan. A separate trace-order test is
registered in the candidate snapshot; its three tests return early when trace
support is absent. Do not manually register this extra test before running
this exact-snapshot experiment. After acceptance, it can be permanently
registered with `breeze_add_test(test_trace_order test_trace_order.c)`.

## Benchmark coverage

- 24 legacy microbenchmarks (v0/v1/v2); 4,096 iterations per ubench sample.
  `parallel.activate_abort_64` measures a tick plus an explicit abort.
- Five legacy agent workloads, sequential and fixed shuffled traversal
  (v0/v1/v2); 10,000 agents by default.
- Advanced guard at the same population and both traversal orders (v0-v4).
  The source derives from the BT8 advanced benchmark. Only setup and event
  collection change. Every configuration includes the same simulation context
  updates and lifecycle checks. The attached modes copy all events to one
  preallocated, volatile, 1,024-entry ring with overwrite-on-wrap and an event
  counter. This is a synthetic sink, not a complete debugger: it neither
  distinguishes event sources nor maintains per-node histories. v3/v4 are
  the same instrumented executable; the sink is selected before warm-up.
  Counts include warm-up and ubench calibration and must not be used directly
  to derive events/second. No terminal I/O is performed by the sink.
- Seven observability microbenchmarks on a 129-node memory sequence (128
  conditions), with plain and fully named leaf definitions. Lookup batches
  contain 4,096 operations; formatting and construction batches contain 32
  complete operations. Instance lookup mostly visits stateless conditions
  plus the root composite. Text and DOT format the named instance through a
  counting writer that touches each nonempty output chunk, not a disk file.
  Construction includes builder creation, appending nodes (and names/IDs for
  named), finalization, builder destruction and tree destruction.
- Untimed allocation-layout probes for the five established fixtures.

Default four repetitions give 216 benchmark processes per compiler; 36
production comparison workloads (24 runtime, 10 legacy population, two
advanced population). Results use paired median ratios and the existing
5% between-process/paired-range and 2.5% ubench CI noise thresholds. Each
paired order is reversed every other repetition, with rotation on the next
pair. This balances relative pair ordering, not all absolute positions or
carryover effects. A single repetition is always SMOKE. `acceptance_gate`
identifies only v0->v1 comparisons; other rows characterize debugging cost.
The runner rejects missing rows, inconsistent fixture metadata, invalid
measurements, failed commands and missing/unexpected attached trace records.

## Acceptance criteria

- Exact source fingerprints and successful correctness gates.
- Existing node counts, state bytes and requested allocation sizes match
  between v0 and v1. Named metadata is definition-owned; unnamed definitions
  may have the additional shared metadata pointer. v2 can have a larger
  instance header, but state size is unchanged.
- No stable material (>10%) regression in representative production workloads;
  investigate substantial or reproducible microbenchmark outliers. Noisy
  comparisons are uncertainty, not passes. Judge an explicit documented
  engineering exception by absolute cost and workload relevance, not by
  silently changing the threshold.
- Tracing-enabled modes are descriptive, not held to the production limit.
  In particular, v4-v2 characterizes incremental cost of selecting one agent;
  v2-v1 measures cost of compiling instrumentation into every agent.
- Inspect generated runtime/cancel/instance `.text` sections and disassembly.
  Identical object instruction bytes are supporting evidence, not a guarantee
  of equal linked-executable performance (layout/relocations may differ).

Results: `summary.csv`, `metadata.json`, `layout.json`, `manifest.json`,
`order.json`, per-process CSV/log files, correctness logs, compile commands
and object disassembly. The summary is regenerated with `--analyze`.
A successful runner exit means collection and correctness/layout checks
succeeded, not that all performance gates passed. The `build/` and `sources/`
directories may be omitted from the archive returned for review.
