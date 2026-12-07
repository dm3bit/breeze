# BT8.6d — dispatcher code-generation recovery

Prerequisites: BT8.5 production sources, BT8.6 benchmark package (including
scripts/run_bt86.py and its six reverse patches), existing BT7 runners, Git,
CMake, GCC/Clang, Python 3 and vendored Unity/ubench. Linux CPU affinity is
required. Run from the repository root. No changes are made to production
sources: variants are built in isolated result snapshots.

- V0: reconstructed BT7 V3.
- V1: BT8.5 unchanged.
- V2: move all seven BT8 dispatcher cases behind one GCC-noinline helper;
  explicitly enumerate those cases in the primary switch.
- V3: same helper, but use default fallback from a ten-type legacy switch.
  Unknown node types still return UNSUPPORTED_NODE in the helper.
- V4: retain all dispatcher cases, extract an inlineable dispatch body;
  GCC always_inline applies to that body, not the recursive tick_node wrapper.
  Clang and other compilers receive ordinary inline.

All patches are independent and apply to V1, not to each other. The exact
runtime hashes for V0/V1 are checked against the previous BT8.6 run. The
runner verifies each candidate changes only src/runtime.c. Tests and benchmark
sources are unchanged between BT8 variants. V0 does not run BT8-only cases.

## Commands

    python3 scripts/run_bt86d.py --cc gcc --cpu 0
    python3 scripts/run_bt86d.py --cc clang --cpu 0

Default: 10 repetitions, 10,000 agents, 24 runtime cases, ten legacy population
cases, 15 new microbenchmarks and two advanced population cases. 820 processes
per compiler (14 legacy process cases x 5 variants + 3 new process cases x 4
variants, times 10). Williams order balances the five legacy variants over ten
repetitions; the four new variants are balanced over each four-repetition block,
with two extra rows at the default ten. Use --repeats 20 for complete balance
of both groups, or --repeats 4 for a shorter diagnostic. The first compiler can
be run alone; do not benchmark compilers concurrently. Test gates build Release
and ASan/UBSan for every selected variant; all benchmarks are Release, no LTO.

    python3 scripts/run_bt86d.py --cc gcc --cpu 0 --repeats 1 --agent-count 100 --advanced-counts 100
    python3 scripts/run_bt86d.py --cc gcc --cpu 0 --build-only
    python3 scripts/run_bt86d.py --analyze benchmark-results/bt86d-...

Optional --variants v0 v1 v2 v3 or --groups runtime agents --skip-new.
Only comparisons with both members selected are emitted. Repeats <3 or
--skip-tests are explicitly diagnostic (SMOKE). The base BT8.6 comparison
thresholds are unchanged: 5% process/paired spread, 10% within-process spread,
2.5% confidence interval, 10% material change. Noisy results are not acceptance.

## Output

summary.csv plus seven individual pair CSV/text reports for the default matrix:
V0 -> V1/V2/V3/V4 (34 legacy workloads each), V1 -> V2/V3/V4 (51 each),
289 rows. New workloads are compared only against V1. metadata.json contains
source and binary hashes, compiler and platform metadata, patch hashes and test
gates. order.json contains actual measurement order. Object disassembly and
symbol sizes are included for every variant. Return a ZIP of the results folder;
large build/ and sources/ directories can be omitted. Preserve all CSV, logs,
metadata, manifest and object/symbol reports.

## Selection

Prefer natural GCC inlining (V2/V3) if it restores legacy performance without
material stable regressions versus V1 in new workloads or Clang. Do not select
by symbol sizes alone. Investigate noisy material estimates rather than assuming
no regression. After selection, repeat the complete BT8.6 acceptance matrix on
the chosen variant; the current BT8.6 reverse patches assume V1, so the final
runner must first reverse the selected dispatcher patch in its isolated V0
reconstruction. Do not apply a production patch yet.
