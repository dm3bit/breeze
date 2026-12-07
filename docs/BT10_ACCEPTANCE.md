# BT10.6 — Composition acceptance

## Scope

Compare the accepted BT9.6 production implementation against BT10.5. No
production changes are part of this package. Run from a Linux checkout containing
BT10.1–BT10.5 and the existing legacy benchmarks (BT7/BT9). The runner requires
Python 3, CMake, Git, GCC or Clang, and initialized Unity and ubench vendors.
GNU-compatible binutils provide optional `.text` and disassembly evidence.

```sh
python3 scripts/run_bt106.py --cpu 0 --cc gcc
python3 scripts/run_bt106.py --cpu 0 --cc clang
```

Use an allowed CPU for affinity. Run separately; avoid competing processes.
Defaults: four independent repetitions, 10,000 agents, Release -O3 -DNDEBUG,
LTO off, two parallel build jobs. Override with `--jobs`, `--count`, `--repeats`,
`--timeout` (per benchmark process), `--output`. `--quick --repeats 1 --count 100`
executes a smoke run without legacy populations or shuffled advanced populations.
`--build-only` reconstructs, tests and probes layouts/code generation without
timing. `--analyze PATH` independently regenerates both CSV reports from raw
logs and the manifest; all planned measurements must be present.

## Variants and isolation

- V0: exact accepted BT9.6 production source; trace off.
- V1: BT10.5 production source; trace off; directly constructed definitions.
- V2: same V1 executable/library, modularly composed advanced guard.
- V1trace: BT10.5 with trace on, correctness/layout only.

The runner copies the source tree and vendored dependencies into a fresh output
directory; it does not modify the checkout. It reverses the five BT10 patches
in V0, excluding docs, and checks the expected changed-file sets. Both variants
must match the provided complete production-source fingerprints before adding
benchmark targets. V0 permanently includes the accepted trace-order test in its
isolated test registration. V1 retains all BT10 composition and example tests.

The baseline is tested in Release and ASan/UBSan with tracing off, and the
candidate in both configurations with tracing off/on (174 CTest target
executions per compiler: 27 x 2 + 31 x 4). The sanitizer runs enable leak
checks and halt on undefined-behavior reports. The trace-enabled baseline was
verified during BT9 and is not repeated here. Linux GNU linker wrapping remains
part of the non-LTO suites. The build-only stage probes all five established
legacy allocation layouts and saves disassembly and raw `.text` when tools
are installed. Identical instruction-section bytes are evidence, not proof of
identical linked code placement or performance.

## Execution benchmarks

24 existing runtime microbenchmarks, ten legacy population workloads (five
kinds x two traversal orders), two named 32-node advanced guard workloads
(sequential/shuffled), and 15 candidate construction workloads. The named guard
fixture uses the BT10.5 shared application model in both source snapshots,
with the population input schedule from BT9.7. All three variants share the
same model and input schedule; V2 destroys its source definitions before any
instances are allocated. Population setup is untimed. Fixture logs record
nodes, instance state, context sizes, operation counts, and shared definition
storage. Direct and composed guard layout must match exactly. This named guard
is not identical to the unnamed BT9.7 population fixture for absolute timing
comparisons. The ordinary legacy source files are identical between snapshots.

Per repetition: 8 runtime processes, 20 legacy population processes, 6 advanced
population processes, 2 construction processes = 36. Four repetitions = 144
processes per compiler. Quick mode: 13 processes per repetition. Alternate and
rotate variant order; case traversal reverses on odd repetitions. This balances
relative ordering but does not perfectly balance every three-way position.

`acceptance_gate=True` covers V0→V1 (36 workloads) and V1→V2 (2 advanced
population workloads), totaling 38 rows per compiler. V0→V2 is also recorded
for context. Construction timings are characterization, not regression gates.

## Construction benchmark

Each reported measurement is per completed construction-and-destruction
operation, normalized by 32 iterations per ubench sample. `source_*` creates
and destroys one 17-node sequence with 16 conditions. `direct_*` builds a
137-node Parallel ALL containing eight such sequences from scratch;
`append_*` builds the equivalent destination from a prebuilt reusable source.

- Borrowed: conditions borrow one immutable unsigned value.
- Owned: each condition copies that unsigned value.
- Named: borrowed conditions carry a copied name and ID (metadata isolated from
  owned parameters).
- `append_owned_1`, `append_owned`, `append_owned_64`: 18, 137, 1089 nodes;
  respectively 1, 8 and 64 source occurrences.
- `library`: create and destroy five named advanced guard source definitions.
- `archetypes_direct`: create and destroy all three named archetypes directly.
- `archetypes_reuse`: compose and destroy the three archetypes using a prebuilt
  library, excluding source preparation.
- `archetypes_full`: create/destroy source library and compose/destroy all three
  archetypes within the timed operation.

The prebuilt sources are prepared before measurement. Direct and composed
construction share builder creation, finalization and destruction costs. All
three repeated-subtree fixture types receive preflight layout equality and
successful execution checks. Construction measurements within one process are
reported in ubench registration order, not randomized; comparisons are
informational and can be affected by allocator/cache/order effects. The BT10.4
semantic differential suite independently verifies trace and callback equality.

## Measurement and interpretation

The summary contains absolute candidate construction timings, BT9/BT10 direct
construction comparisons and five direct-versus-composed construction ratios.
`reference_benchmark` disambiguates cross-workload construction rows. Timing
normalization is per root tick, agent update, tick+abort or construction
operation as labeled. The paired estimate is the median of per-process ratios.
At fewer than three repetitions, all rows are SMOKE. Otherwise, NOISY is
reported if either variant or paired ratio has range/median >5%, or if any
within-process confidence estimate exceeds 2.5%. Stable paired changes above
+10% are REGRESSION; below -10% IMPROVEMENT; otherwise OK. Stable self-comparisons
are ABSOLUTE. Do not infer equivalence from NOISY rows or smoke measurements.

The report expects 68 rows for the full matrix, including 38 acceptance rows,
and 55 rows for quick mode. Layout evidence in `definitions.csv` shows requested
shared allocation bytes, not allocator usable bytes or process RSS. The
ownership descriptors add shared storage only when parameters are owned. The
runner validates unchanged legacy layouts and the exact direct/composed guard
layout, and checks that shared definition increases arise only in owned storage.

## Evidence and remaining gates

Keep `metadata.json`, `manifest.json`, `order.json`, `layout.json`,
`definitions.csv`, `summary.csv`, compiler/test logs, raw benchmark CSV/logs and
machine-code records. `sources/` and `build/` can be excluded when archiving.
The accepted BT9 baseline fingerprints and the exact BT10.5 fingerprints are
bundled in `scripts/bt106`. Source hashes in metadata include the isolated
benchmark and test registration changes.

Local verification: GCC quick one-repetition/100-agent smoke and Clang full
one-repetition/10,000-agent smoke (49 timed processes total), all 348 CTest
target executions passed. The local layout and `.text` checks pass on both
compilers. Controlled four-repetition acceptance on the target machine remains
pending. The runner does not repeat allocation/cancellation timing, full
observability characterization, LTO, MSVC, ARM64 or C++ consumer verification.
