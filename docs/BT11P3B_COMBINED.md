# BT11P.3b — Combined agent storage

Experiment only; no production changes. Compare V4b (`contiguous_index`) and V4c
(`contiguous_linear`) with V5a (`combined_index`) and V5b (`combined_linear`).
All four call the same compact `bt11p2d_tick` symbol, retain the existing 160-byte
state and full guard context, and use the same input updates and status checks.
The combined variant uses a typed slot containing an instance followed by its
context. The actual size, alignment and context offset are derived using
`sizeof`, `_Alignof` and `offsetof`; no fixed numeric ABI offsets are assumed.
The compact header retains its tree, state and context pointers. Slots must
remain at stable addresses while live; validate the tree once before init,
finalize via `bt11p3a_fini` before reuse or freeing the backing allocation.
Combined initialization zeroes the context (including diagnostic counters).
Never use the heap-owning `bt11p2d_destroy` on external slots.

On the verified x86-64 ABI, with tracing off, the instance is 192 bytes,
context 200 bytes, combined stride 392 bytes, with zero additional padding.
With tracing on, the corresponding sizes are 208, 200 and 408 bytes.
Separate arrays and combined slots have equal requested storage for matched
traversal modes (400 bytes indexed, 392 bytes linear, trace off). Combined
layout replaces two backing allocations with one, but changes address
calculation and streaming stride as well as placement. It does not eliminate
header pointers. No conclusions about application-only access are possible
from these complete-agent benchmarks.

Run after extracting into the BT11 repository:

```sh
python3 scripts/run_bt11p3b.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p3b.py --cpu 0 --cc gcc
python3 scripts/run_bt11p3b.py --cpu 0 --cc clang
```

Run compilers separately. Default 1k/10k/100k, four timing repeats, three counter
repeats at largest population: 72 timing and 18 counter processes per compiler.
Use `--counts 100000` for a focused run (24 timing + 18 counter processes).
Use `--no-counters` if unavailable. `--verify-only --sanitizers` runs the
trace/nontrace Release and instrumented differential checks. `--analyze DIR`
regenerates reports. Hardware counters are measured separately from timing.
Matched layout variants are adjacent and rotate through order positions.
The runner checks production and historical experiment fingerprints, semantic
checksums before/after destruction, and backing storage accounting. No timing
acceptance threshold is imposed; prioritize paired ratios and counter evidence.

Primary comparisons: `combined_index/contiguous_index` for both orders and
`combined_linear/contiguous_linear` for sequential. Linear modes reject shuffled
order. The new checker exercises 32 interleaved paired agents for 1,024 ticks,
slot reuse, detached trace reuse, invalid storage rejection and targeted
lifecycle scenarios against generic Breeze. The included verification archive
contains local Release/sanitizer checks (GCC 14.2 and Clang 17), all six quick
cases each, one GCC 100k smoke run, and a longer GCC run interrupted after two
complete repetitions. The separate `large-two-complete` report is generated
from those two repetitions only; it is not a complete three-repeat experiment.
Hardware counters were disabled locally. The actual benchmark loops were also
sanitized separately for all six cases on both compilers at 257 agents.

Limitations: fixed validated guard only, preconstructed homogeneous populations,
no application-only throughput, no allocation/churn or parallel measurement.
Local timing results are diagnostic, not controlled acceptance. Source includes
prior experimental implementation translation units to preserve their contents;
this is not a proposed production code organization. No full production CTest
matrix was rerun because the production sources are byte-identical.
