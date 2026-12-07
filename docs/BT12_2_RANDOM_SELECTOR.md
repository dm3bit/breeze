# BT12.2 — Random selector

Implements the random (memory-only) selector from BT12.1. Weighted and utility
selectors are intentionally not included.

## API and contract

```c
const breeze_random_selector_desc_t config = {
    .random = agent_random,
    .parameters = NULL,
};
breeze_builder_random_selector(builder, &config);
/* Append one or more direct children, each of which may be a subtree. */
breeze_builder_end(builder);
```

The callback has signature `uint32_t (*)(void*, const void*)`. The descriptor is
copied and the parameter target is borrowed; it must outlive all trees using it.
`breeze_std_random_fn` remains a compatible alias of `breeze_random_fn`.
For unbiased sampling, draws must be uniform across the full 32-bit range;
rejection may call the callback again, so a constant or broken RNG that always
returns a rejected value can fail to terminate. Independent instances should use
independent RNG state; synchronization of shared callbacks is the application's
responsibility. The sole remaining candidate needs no random draw.

Each activation samples without replacement. FAILURE removes the candidate for
that activation; RUNNING retains it; SUCCESS or exhaustion ends the activation.
Cancellation, explicit abort and runtime-error recovery clear selection progress
and invoke existing descendant cancellation rules. A sleeping instance retains
its selection. Empty selectors and missing callbacks are builder errors.

## Representation

The immutable descriptor contains the callback, borrowed parameters and direct
child count. Unlike the optional separate shared root table proposed in BT12.1,
this implementation uses existing preorder subtree boundaries to initialize the
candidate array once per activation. This avoids additional shared allocation,
relocation and ownership work. Appended trees recompute their layout and count.

The instance stores a 32-bit running preorder index, a 32-bit remaining count,
and a flexible array of 32-bit candidate root indices. On the tested platform
this is 8 + 4*k bytes of selector payload for k direct children, excluding
alignment padding and descendants' state. Lazy Fisher–Yates swaps the chosen
entry with the last remaining entry. Bounded rejection discards the incomplete
upper interval of the 32-bit draw range before modulo reduction.
Initialization is O(k), each draw is O(1) expected for uniform draws, and resume
is O(1) selector overhead; all-failure traversal is O(k) expected excluding
child execution. No execution-time allocations. Indices are full-width, not
restricted to 255 children. The node descriptor's size is unchanged on the
tested architecture (the added data fits in the existing union).

Inspection exposes RANDOM_SELECTOR with memory policy and the existing composite
state kind (running preorder index, or SIZE_MAX). Text/DOT labels and generic
trace events work without additional trace kinds. Scheduler and batch APIs are
unchanged.

## Verification

Local GCC 14.2 Release and Clang Debug with tracing, ASan and UBSan: 41/41 CTest
targets in each. The new Unity target contains eight tests, covering scripted
rejection, no replacement, running fallback, fresh activations, single child,
exhaustion, independent instances, cancellation and error recovery, composition
with source destruction and a selected root above 255, DOT output, invalid
configuration, allocator failures and no tick-time allocator calls, reactive
parent preemption and production sleep/request/batch integration with tracing.
No statistical distribution test or dedicated multithreaded random-tree test has
been performed; uniformity follows from the rejection/swap algorithm under its
RNG contract. No new advanced-selector performance benchmark is required here.

The existing `run_bt11i2.py` regression harness was reused with a frozen BT11I.7
baseline, 100,000 GuardAI agents, 30 warmup and 60 measured frames, 3 repeats,
GCC Release, CPU 0. All 12 runs have identical semantic digests. GuardAI stride
216 B, condition 32 B, WaitTime 56 B, aligned parallel 304 B are unchanged.
Median mean latency in the local container (microseconds): full 6034.50 ->
6246.31 (+3.51%), mixed 2165.58 -> 2222.30 (+2.62%). Local tails were noisy;
this is not proof of performance neutrality. Hardware comparison is recommended.
The ordinary runtime dispatcher is changed by adding the new node case, so
code-generation effects are possible even on trees without random selectors.

## Repeat on target hardware

Before applying the patch, create a worktree from the committed BT11I.7 state
(e.g. `bt11i-complete`). Ensure the benchmark sources are present in both trees.
After applying, run the standard Release and sanitizer/trace test suites, then:

```sh
python3 scripts/run_bt11i2.py --baseline ../breeze-bt11i-base --cc gcc --cpu 0 --frames 60
```

This reuses the existing harness, so its default output prefix is `bt11i2-`.
Use `--out benchmark-results/bt12_2-regression` for a distinct new directory.
