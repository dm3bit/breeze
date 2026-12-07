# BT11P.3c — Compact application context

Experimental fixed guard only; no production changes. Use separate contiguous
compact instances and separate context arrays. Compare three compile-time
context layouts with indexed sequential/shuffled and direct linear traversal:

- `original`: original 200-byte context (V4b/V4c control).
- `reordered` (V6a): same fields/types, alignment-friendly grouping (192 B).
- `narrow` (V6b): reordered layout, all 38 diagnostic counters use uint16_t
  instead of unsigned (120 B). Random samples remain uint32_t; clock stays
  double; active flags and every counter update remain present.

Sizes are measured on x86-64, not universal ABI guarantees. The instance
remains 192 B (160 B execution state plus 32 B header) with tracing off.
Each layout is compiled into a distinct executable from the same fingerprinted
executor, with a forced include of the experimental guard model header. This
ensures all callback implementations, including the callbacks stored in the
canonical definition for cancellation, agree on the context type. The model
retains the same include guard as the original to prevent double definitions.
Callback bodies and tree construction are copied unchanged. Do not mix trees,
contexts, or objects compiled with different layout flags. The original model
and all earlier benchmark files remain unchanged. Separate executable code
placement/compiler optimization can affect timing; this experiment measures
both representation and its associated generated code, not a pure cache study.

## Bounded counter contract

Only the fixed guard and the harness's zero-initialized contexts are supported.
Each of the nine application actions occurs once in the tree. The existing
composite/decorator semantics evaluate each node at most once per root tick
(no immediate retry/repetition loops), and each action enters, ticks, exits,
and aborts at most once per root tick. Each random draw callback occurs in one
node and draws at most once per visit. A final cancellation can add one exit
and one abort to a running action. Search ticks can reset, which only reduces
its value. Therefore, with 256 warm-up sweeps, at most 65,000 measured sweeps,
and final cancellation, every counter is bounded by 65,257, below UINT16_MAX.
No timed overflow checks are required within this constrained workload. The
bound is not a general-purpose guarantee for arbitrary definitions, nonzero
initial counters, or an indefinitely running application. The executable
rejects >65,000 measured sweeps for every layout; the runner caps sweep targets
identically for small counts. The runner tests 65,000 and 65,001 explicitly
outside measured workloads and compares status/application/destruction digests
across layouts. The fixed topology and configuration are validated before use.

## Verification

The checker uses the existing compact-vs-generic differential tests under each
layout, including active wait payloads, lifecycle counters, reset, targeted
clock/cooldown/preemption cases, and trace ordering. It additionally hashes
normalized per-comparison application fields and root statuses (excluding
padding and the unused name pointer) so each layout's transcript must agree.
The population harness retains the same input updates, per-visit checks and
semantic digests before and after destruction. The analyzer requires matched
checksums across layouts and traversal order for the same sweep count. No
counters are removed, and no simulation input is shared or skipped.

## Run

Unzip at repository root after BT11P.3b (package contains earlier dependencies).

```
python3 scripts/run_bt11p3c.py --cpu 0 --cc gcc --quick --repeats 1
python3 scripts/run_bt11p3c.py --cpu 0 --cc gcc
python3 scripts/run_bt11p3c.py --cpu 0 --cc clang
```

For a focused run, use `--counts 100000`. Use `--no-counters` if perf events
are inaccessible. `--verify-only --sanitizers` verifies all three layouts
against generic execution in Release and sanitizer configurations, with trace
on/off, and checks maximum-duration acceptance and rejection. Default: four
timing repetitions, 1k/10k/100k agents (108 timing processes), three counter
repetitions at largest population (27 counter processes). Quick mode has nine
timing cases and nine counter attempts with one repetition. Reports retain
raw timings, ratios, layout, storage, counters, repeated counter statistics,
environment endpoints, metadata and manifests. `--analyze DIR` regenerates
reports. Exclude executable binaries and build directories when archiving.

## Deferred

Hot/cold separation and production-like diagnostic-free workloads are separate
experiments: neither is part of the primary equivalent comparisons. An
unbounded context representation must retain full counter width or define an
explicit overflow policy. No production API is introduced. This benchmark does
not measure multiple archetypes, dynamic population churn, other ECS systems,
multithreading or actual game logic. Local timings are smoke diagnostics only;
controlled user measurements and hardware counters are required for acceptance.
