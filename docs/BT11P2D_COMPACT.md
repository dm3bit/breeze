# BT11P.2d — Compact specialized state (V3a)

## Scope

This is an experimental reference for the exact, fingerprinted 32-node advanced
Guard, not a new Breeze production API. Keep the accepted BT11.5 production
sources and all BT11P.2c benchmark dependencies unchanged. The primary comparison
is `compact` (V3a) versus `offsets` (V2c); `advanced` (V0) remains the original
interpreter control. V1/V2a/V2b remain available in their previous runner but are
not repeated in this focused matrix.

V3a derives its fixed control flow, constant callbacks and configuration from
V2c. It preserves the original double-precision time semantics, independent
activation flags, the two standard wait payload layouts and the 200-byte
application context. It does not introduce bit packing, a combined application
allocation, contiguous instance storage, hot/cold splitting, prefetching,
multithreading or changes to evaluation frequency.

## Representation

On the tested x86-64 ABI:

| Component | Bytes |
|---|---:|
| Two original wait payloads (32 bytes each) | 64 |
| Four decorator timestamp pairs (two doubles each) | 64 |
| Eight byte-sized absolute child cursors | 8 |
| Thirteen independent action flags | 13 |
| Three timeout-active and two cooldown flags | 5 |
| Final alignment padding | 6 |
| Total compact state | 160 |

The state shrinks from 226 to 160 bytes. The invalid cursor sentinel is
`UINT8_MAX` rather than the generic `UINT32_MAX`; live indices are still absolute
preorder node indices. Timer flags are separate from timestamp pairs, avoiding
per-timer trailing padding. Both wait payloads are retained in their original
32-byte shape so their standard callback semantics remain unchanged.

`bt11p2d_instance_t` is a separate opaque experimental type. Its header matches
`sizeof(breeze_instance_t)` (32 bytes without trace, 48 with trace), retains a
context pointer and a state pointer, and is allocated together with the compact
state in one `malloc` per instance. Static assertions check header footprint,
state placement, wait layout and slot counts. The actual sizes are reported by
`sizeof` in the benchmark and checked by the runner. Complete requests are
258 -> 192 bytes without tracing and 274 -> 208 bytes with tracing.

## Lifetime and validation

1. Create the canonical tree with `bt11p2b_create_tree()`.
2. Require `bt11p2c_compatible(tree)` before creating the compact population.
   This is the same validated topology/configuration/layout contract as V2c.
3. Create instances with `bt11p2d_create(tree, context)`; use only
   `bt11p2d_tick`, `bt11p2d_abort`, `bt11p2d_set_trace`, `bt11p2d_destroy`.
4. Destroy all instances before destroying the immutable tree or contexts.

Creation assumes the caller performed the compatibility check once, not once per
instance. A compact instance must never be passed to generic Breeze instance APIs.
The compact trace callback also receives a separate typed handle. The state and
header layouts are experimental ABI-specific references; unsupported layouts
are rejected by the existing compatibility check or compile-time assertions.

## Cancellation and correctness

Compact cancellation retains the production sparse stateful-index range search
and preorder iteration; the per-node state reset dispatch maps to the compact
fields. It clears the activation flag before calling the original descriptor's
exit callback, emits the same trace order, and retains completed cooldown history
on subtree abort. Explicit abort, error recovery and destruction clear history.
Wait payload storage is reset by action enter, not by subtree cancellation.
Consequently, V3a measures the compact layout and the associated new cancellation
mapping together, not an isolated reduction in bytes with byte-identical code.

`bt11p2d_check.c` compares V3a against the generic interpreter on 32 interleaved
independent agent pairs for 1024 ticks (32768 paired ticks), with periodic resets,
nonfinite/negative/backward clock samples, deterministic random samples, exact
root statuses, all application counters and semantic state fields. Active wait
payloads are compared fieldwise (including sampled duration and timestamps), not
by padding bytes. Tracing-enabled builds compare the ordered event stream and
exercise the busy-state reentry contract. Targeted checks cover special-attack
preemption, completed cooldown retention and expiration, invalid clock handling,
retreat timeout boundaries, normal recovery wait, random patrol wait and reuse.
The test does not establish arbitrary-tree equivalence or inject invalid action
return statuses; the exact guard's callbacks are fixed.

## Run

Extract this package into the repository after BT11P.2c. The script verifies the
26 production fingerprints, all prior BT11P.2c benchmark fingerprints and the
new experimental fingerprints. It builds fresh trace-OFF and trace-ON Release
libraries, compiles with strict warnings and executes differential checks before
any timing.

```sh
python3 scripts/run_bt11p2d.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p2d.py --cpu 0 --cc gcc
python3 scripts/run_bt11p2d.py --cpu 0 --cc clang
```

The default is three variants, three population sizes (1k/10k/100k), two traversal
orders and four independent timing repetitions: 72 timing processes. The nine
Linux performance events are attempted separately at the largest size, now with
three repetitions per variant/order (18 counter processes). `--counter-repeats 1`
restores the previous single-counter-run protocol; `--no-counters` skips that
phase. Missing events are not zeros. `--counts 100000` focuses on the main
population; `--large` adds 1m (considerably more memory/time).

Each timed process retains 256 warm-up sweeps and the same input-update loop,
population initialization, fixed shuffle, status validation and minimum visit
target as earlier guard benchmarks. Mode selection is outside the inner loop.
The runner randomizes workload blocks and places the matched variants next to one
another, rotating permutations across repetitions. Use `--repeats 6` to cover
all six within-block orders. Allocation, destruction, application checksumming and
counter setup are outside the timed region. Status and application-state digests
(including all lifecycle counters before and after destruction) must match across
both traversal orders and all variants with the same sweep count. Layout equality
is required for V0/V2c and header/context equality for V2c/V3a.

Optional fresh ASan/UBSan differential checks (trace OFF and ON):

```sh
python3 scripts/run_bt11p2d.py --cc gcc --cpu 0 --verify-only --sanitizers
python3 scripts/run_bt11p2d.py --cc clang --cpu 0 --verify-only --sanitizers
```

The runner records configuration, compile/test logs, raw timing/counter logs,
`raw.csv`, `summary.csv`, `ratios.csv`, `layout.csv`, `counters.csv`,
`counter_summary.csv`, executable symbols and disassembly. `environment.csv`
records available frequency and thermal-zone samples before and after each
process, not in-run averages. Counter summary retains sample counts, spread and
minimum running fraction. Timing results with fewer than three repetitions are
SMOKE; spread above 5% remains NOISY. Analyze existing complete results with
`--analyze <result-directory>`.

## Decision gate

The primary question is whether V3a improves cycles and execution time at large
population sizes while reducing requested storage. The new cancellation mapping
and typed memory access also change code generation, so use repeated counters to
interpret the result rather than attributing all changes to cache locality.
Packed flags (V3b), tighter wait storage, hot/cold state and application-layout
experiments are deferred until the V3a result is known. No production API or
backend decision is implied by this experimental reference.
