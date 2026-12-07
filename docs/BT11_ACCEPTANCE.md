# BT11 correctness and performance acceptance

Run from the BT11.5 repository with initialized Unity and ubench vendors, Linux,
Python 3, CMake, Git, GCC or Clang, and GNU binutils. No source changes or
benchmark registration are made to the working repository. The runner creates
isolated copies, reverses BT11.5 through BT11.1 for V0, and verifies the complete
production-source fingerprints against BT10.5 and BT11.5. Existing legacy
benchmarks must be present. The package supplies its own BT10 guard helpers and
construction benchmark, identical for both variants.

## Commands

```
python3 scripts/run_bt116.py --cc gcc --cpu 0
python3 scripts/run_bt116.py --cc clang --cpu 0
python3 scripts/run_bt116.py --cc gcc --cpu 0 --quick --count 100 --repeats 1
python3 scripts/run_bt116.py --cc clang --cpu 0 --build-only
python3 scripts/run_bt116.py --analyze benchmark-results/bt116-YYYYMMDD-HHMMSS-XXXXXX
```

Use an allowed CPU and run the two compilers separately. `--output` selects an
unused output directory; `--jobs` controls build parallelism. The default is four
independent processes per variant/case, on CPU 0, with 10,000 legacy/lifecycle
agents. Advanced populations use 1,000, `--count`, and 100,000 agents (duplicates
removed). Quick mode omits legacy populations and uses one advanced sequential
case and the action-only lifecycle cases. A complete default repetition is 136
processes, quick mode 32. Full measurements can take considerably longer than the
smoke run. `--timeout` is a per-benchmark-process limit (default 180 seconds).

## Variants and gates

- V0: accepted BT10.5, ordinary instance allocation.
- V1: BT11.5, ordinary instance allocation.
- V2: BT11.5, explicit default allocator adapter with custom instance prefix.
- V3: BT11.5, contiguous caller-provided storage, one preallocated backing block.

V1/V2/V3 share the same candidate binary. V0/V1 use the same benchmark sources.
The storage mode is selected once, outside the timed loops. The compiler can
still specialize the baseline factory differently; linked placement and codegen
are not guaranteed identical. V0 to V1 execution and lifecycle comparisons are
primary gates; construction and alternate-storage comparisons are informational.
The full matrix has 60 primary gates and 181 comparison rows; the quick matrix
has 29 gates and 66 rows. No automatic pass is implied by script completion.

## Workloads

24 legacy root-tick cases (including the activate+abort case), ten legacy
population cases, six advanced guard population cases (three sizes, two traversal
orders), twenty lifecycle cases (five definitions, four operations), fifteen
BT10 construction cases, and one dedicated 129-node named/owned construction
fixture. The advanced model uses deterministic inputs and random samples; 256
warm-up sweeps and the BT10 batching policy remain in place. Tree construction,
instance creation, and ordering are outside the execution interval.

Lifecycle measures separate phases with CLOCK_MONOTONIC: create, inactive
destroy, active destroy, and immediate create/destroy churn. One discarded
warm-up and seven timed batches per process; the median of the seven ns/op
values is the process estimate. The external backing allocation and pointer
array setup are excluded; churn walks preassigned slots rather than using a
free-list. Heap churn can reuse the same allocation repeatedly, whereas external
churn walks a contiguous region, so this is a storage-policy comparison, not a
benchmark of a complete production pool. The test validates cancellation counts.

The arena benchmark compares the same named, owned 129-node tree with heap
construction or two preallocated bump arenas. Build, finalization, destruction
and cursor reset are timed. Backing allocation and debug poisoning are excluded;
logical allocation counters must reach zero after each operation. Arena peaks
are logged. The existing BT10 construction benchmark uses 32 operations per
ubench sample and fixed registration order; its results are informational.

## Verification and statistics

For each compiler, the runner executes Release and ASan/UBSan tests for BT10,
BT11 trace-off and BT11 trace-on (31+36+36 tests per build type, 206 executions).
Leak detection and UBSan halt are enabled for sanitizer runs. The five legacy
footprint probes require unchanged default instance layouts and exactly 32
additional shared-definition bytes on the tested x86-64 ABI; this is an
intentional ABI-specific acceptance rule. Runtime, cancellation and instance
object .text sections and disassembly are saved. Instance code is expected to
change; runtime/cancellation byte equality is reported, not assumed. Layout
checks in the storage benchmark report guard requested size and external stride;
custom prefix storage is documented by BT11.3 and exact release sizes tested by
its allocator tests. No malloc_usable_size call is made on interior custom or
external pointers.

Process order rotates and reverses across repetitions. Ratios are paired by
repetition, with median ratio as the change estimate. More than 10% is material;
more than 5% process spread or paired ratio spread, or ubench confidence above
2.5%, is NOISY. Lifecycle also checks within-process seven-batch spread against
5%; its confidence field is zero (not a calculated confidence interval).
Fewer than three repetitions are always SMOKE. Stable improvements/regressions
are classified; noisy results do not establish equivalence. Summary rows report
ns/root-tick, ns/agent or ns/operation as appropriate.

Archive the output directory excluding `sources/` and `build/`. Include raw CSV
and logs, metadata, manifest, order, layout, summary, and object section files.
The runner records compiler, CPU, source and executable hashes, compile commands,
power profile and git status when available. Re-analysis does not run benchmarks.

## Limitations

Linux x86-64 focused. No LTO, MSVC, ARM64 or C++ consumer acceptance, no exhaustive
allocation timing or standalone cancellation matrix. Active destruction includes
cancellation. Performance conclusions require controlled repeated results on the
user's hardware; local smoke timings are diagnostics only. The local final
runner passed all 412 correctness target executions across GCC and Clang, with
one complete GCC quick experiment and a Clang build-only check. The full default
matrix is not yet measured.
