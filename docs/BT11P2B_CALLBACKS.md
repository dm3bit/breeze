# BT11P.2b — Callback and configuration specialization

This is a benchmark-only experiment on the accepted BT11.5 production library.
Install after BT11P.2 (including the GCC 13 initialization fix). No production
source or public API changes are made. The runner verifies the production and
experimental input fingerprints before compilation.

## Variants

- `advanced` (V0): ordinary Breeze interpreter.
- `specialized` (V1): the corrected fixed-topology executor from BT11P.2a.
- `callbacks` (V2a): known action enter/tick/exit, condition and native timed
  decorator clock targets. Configuration/parameter pointers and execution-state
  offsets still come from the original nodes. Standard leaf implementations are
  copied from the pinned `src/std.c` so the optimizer can see them; nested
  predicate/random/clock callbacks still use the loaded configuration.
- `constants` (V2b): additionally supplies fixed action kinds, standard leaf
  configurations and native decorator durations, permitting constant propagation
  and optimization of nested callbacks. Execution-state offsets remain dynamic.

All four use the same named guard definition, instance representation, context,
input updates, allocation strategy, order array, warm-up, status validation and
checksum. Generic cancellation/reset is retained; its callbacks are not
specialized. V2a/V2b use copied standard leaf implementations and the matching
private wait-state type; this is an experimental duplication, not a production
extension point. The compiler may choose whether to inline individual calls.

The new executors are restricted to the canonical guard created by
`bt11p2b_create_tree()`. `bt11p2b_compatible()` checks topology/policies,
callback identity, semantic parameter values, owned record sizes, state offsets,
size/alignment and action layout against a newly constructed reference. It is
called once before creating the population, outside timing. It is not a validator
for corrupt or untrusted private tree objects. Do not call these executors on
unvalidated trees or mutate a definition while executing. The guard model and
specialization source are pinned because the constant configuration is coupled
to that model. The two generated executor bodies deliberately retain the V1
structure; this is not a general-purpose code generator.

## Running

```
python3 scripts/run_bt11p2b.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p2b.py --cpu 0 --cc gcc
python3 scripts/run_bt11p2b.py --cpu 0 --cc clang
```

Run compilers separately. `--counts 100000` isolates the largest ordinary
population, `--no-counters` skips PMU attempts, and `--large` includes one million
agents. Default: 4 variants, 3 counts, 2 traversal orders, 4 repetitions (96
processes) plus 8 counter processes. The runner requires Linux, Python 3, CMake,
GCC or Clang, taskset, and GNU-compatible nm/objdump/size. Analysis uses paired
ratios: V1/V0, V2a/V1, V2b/V2a, V2b/V0, and shuffled/sequential for all variants.
The stability threshold remains 5%; fewer than 3 repetitions are smoke only.

Correctness runs precede timings: each candidate is checked against the generic
interpreter for 32 seeds x 1024 ticks, including explicit resets, invalid clock
samples, application counters, public inspection and trace event ordering.
Compatibility rejection tests cover changed duration, probability, action kind,
condition callback and state offset. Invalid application-return statuses and
opaque standard-action payload bytes are not independently compared. No claim
of exhaustive semantic equivalence is made.

The runner also records object symbol sizes and disassembly. `size` reports
whole-object text (including non-executor code); symbol sizes do not necessarily
include out-of-line helpers. Neither measures a many-archetype instruction cache
working set. Compare timings/counters within this experiment, not across binaries
from BT11P.2a.

Local smoke results are diagnostic only. Hardware counters were not collected
locally. The controlled measurements on the target machine are pending.
