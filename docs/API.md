# Breeze API guide

The public contracts are in `include/`. The examples below and linked guides
use the production library after BT12. Private structures, sizes and symbols
are not API commitments.

| Header | Purpose |
|---|---|
| `breeze.h` | Builders, trees, instances, execution, batch operations and scheduling |
| `breeze_allocator.h` | Allocator contract |
| `breeze_std.h` | Standard actions and conditions |
| `breeze_inspect.h` | Definition metadata and quiescent instance inspection |
| `breeze_trace.h` | Optional execution events |
| `breeze_visualize.h` | Text and Graphviz output |

## Ownership and construction

A builder owns mutable construction storage. Append nodes in preorder; close
every composite or decorator with `breeze_builder_end`. Leaves do not require
a closing call. A tree has one root; composites require at least one child,
decorators exactly one. The current depth limit is 128. Builder errors are
sticky; inspect `breeze_builder_get_error` and reset or destroy the builder.
`breeze_builder_build` returns a separately owned immutable tree or NULL. It
does not consume the builder. Reset retains capacity, not the old definition.

Descriptors are copied, but their parameter pointers are borrowed unless an
explicit `_copy` operation is used. Copied parameter bytes do not recursively
copy nested pointers. Standard behavior helpers copy their configuration structs.
See [OWNED_PARAMETERS.md](OWNED_PARAMETERS.md) and
[COMPOSITION.md](COMPOSITION.md) for ownership and reusable subtrees.

Instances borrow their finalized tree and optional application context. Destroy
all instances before destroying the tree. Keep borrowed parameters, allocator
contexts and callback resources valid throughout their required lifetimes,
including cancellation during destruction. Instances sharing a tree have
independent execution state.

## Callbacks and action state

Conditions require a non-NULL boolean callback. Actions require a tick
callback; enter and exit are optional. An action is marked active before enter.
RUNNING preserves activation. SUCCESS and FAILURE deactivate it before the
corresponding exit callback; cancellation deactivates it before exit(ABORTED).
Every activation has at most one exit. Invalid callback status triggers
whole-instance cancellation and an error, not ordinary FAILURE.

For no application state, set `state_size` and `state_alignment` to zero;
callbacks receive NULL state. Otherwise supply byte size and a power-of-two
alignment up to `_Alignof(max_align_t)`, typically `sizeof(T)` and `_Alignof(T)`.
State is not automatically zeroed or cleared: initialize before reading, usually
in enter, for every activation as required. Do not retain state pointers past
instance destruction. Context and parameters may be NULL if the callback
supports them. Callbacks must return normally, not escape via longjmp.

## Execution

`breeze_tick(instance, &status)` returns an error separate from the tree result.
On error the output status is unchanged. Invalid arguments and busy-instance
rejection do not start execution; errors during evaluation abort outstanding
progress and clear cooldown history. Root terminal results permit a new
activation on the next tick.

| Node | Behavior |
|---|---|
| Sequence | Continue on SUCCESS, stop on FAILURE or RUNNING. |
| Selector | Continue on FAILURE, stop on SUCCESS or RUNNING. |
| Memory composite | Resume the running child on the next visit. |
| Reactive Sequence/Selector | Start at the first child each visit; evaluate a replacement before aborting the displaced running subtree. |
| Random Selector | Sample without replacement during an activation; retain a running child. |
| Weighted Selector | Sample eligible positive weights without replacement; zero excludes a child, default weight is 1. |
| Memory Utility Selector | Capture scores once per activation, retain ranked fallbacks and running child. |
| Reactive Utility Selector | Reevaluate scores on each visit; use hysteresis to retain or preempt the running child. |
| Parallel ALL/ANY | Visit pending/running children in declaration order, cache terminal results, stop on decisive failure/success respectively. |
| Inverter, Succeeder, Failer | Transform terminal status, preserve RUNNING. |
| Repeat(n), Retry(n) | Require n successes or permit n attempts respectively; visit child at most once per outer tick. |
| Unbounded repetition | RepeatForever, RepeatUntilFailure, RetryUntilSuccess; at most one child visit per outer tick. |
| Timeout, Cooldown | Limit visits or block subsequent visits after success, with tick-count and clock-based variants. |

Parallel is cooperative, not threaded. ALL succeeds when all children succeed;
ANY fails when all fail. A decisive result aborts remaining active descendants
in declaration order and resets progress. Explicit `breeze_instance_abort`
resets execution progress and interrupts active actions synchronously; repeated
abort is safe. Destruction aborts before releasing storage. Destroy(NULL) is
harmless. Tick and abort reject same-instance reentry with BREEZE_ERROR_BUSY;
same-instance destruction from its own busy callback is ignored.

### Advanced selectors

Use the existing application RNG callback for both randomized selector types.
Configure weights and utility callbacks on completed direct children by
zero-based child ordinal, not preorder index. Weights must be finite and
nonnegative. Utility scores must be finite; only positive values are eligible.
Equal utility scores prefer declaration order except that reactive selection
retains an equally desirable running child. An invalid utility score triggers
BREEZE_ERROR_INVALID_UTILITY and ordinary runtime error recovery. Score
callbacks should be observational and independent of evaluation order.

For reactive utility selection, retain an eligible running child when the best
alternative's score improvement is at most the finite nonnegative switch
threshold. Otherwise abort it **before** executing the replacement. Failed or
preempted children are not retried within the same visit. Memory utility uses
threshold zero. The two ordinary reactive composite types retain their distinct
replacement-before-abort semantics. See `examples/selector_npc.c` and the
[advanced selector guides](README.md).

### Time and scheduling

`breeze_std.h` supplies WaitUntil, WaitWhile, RandomChance, WaitTime and
RandomWaitTime. Time-based nodes use application-provided simulation clocks,
not a hidden wall clock. Time can advance between ticks; tick-count decorators
advance only on visits. Invalid or backwards clock samples fail according to
the relevant node contract. See [STANDARD_BEHAVIORS.md](STANDARD_BEHAVIORS.md),
[TIMEOUTS.md](TIMEOUTS.md), [COOLDOWNS.md](COOLDOWNS.md) and
[UNBOUNDED_REPETITION.md](UNBOUNDED_REPETITION.md).

## Memory and population execution

Custom allocators can be selected independently for builders, tree definitions
and instances. Instances also support caller-owned, suitably aligned, stable
storage with no declared type (e.g. malloc-backed storage). Query required
size, alignment and stride rather than relying on private layout. Check
multiplication for overflow before allocating a contiguous population. Destroy
every live instance before reusing its slot. See [ALLOCATION.md](ALLOCATION.md)
and [BT11I3_POPULATION_STORAGE.md](BT11I3_POPULATION_STORAGE.md).

`breeze_tree_get_instance_memory_size` measures the execution state region,
not total storage; `breeze_instance_get_storage_size` includes the instance
header and required padding, and `breeze_instance_get_storage_stride` gives
an aligned slot spacing. Library ticking, abort and steady-state batch execution
allocate no heap storage. Application callbacks may allocate.

`breeze_tick_range` and `breeze_tick_indexed` synchronously tick initialized
slots in a borrowed `breeze_batch_storage_t`. Results are in selection order.
Structural errors leave all inputs/results unchanged. Otherwise the batch
continues after an individual error; inspect each result's error, not only the
batch return value. Serial indexed duplicates are evaluated repeatedly.
See [BT11I4_BATCH_EXECUTION.md](BT11I4_BATCH_EXECUTION.md).

## Scheduling and concurrency

The optional fixed-population scheduler selects due slot indices, not actions
or instances. Static and dynamic schedulers accept explicit positive periods
and phases. `breeze_schedule_balance` assigns ordinal-balanced phases.
Dynamic schedulers support frequency changes and opt-in sleep/wake.
`breeze_scheduler_get` reads a dynamic slot's current period and phase in
logarithmic time in the number of configured periods, without allocation or
mutation. It also works for sleeping slots and after the terminal frame;
invalid arguments (including static schedulers) leave the output unchanged.
`breeze_scheduler_set_period_ex` performs the same operation as the original
setter, reporting whether membership actually changed through a required
boolean output. Unchanged assignments preserve phase. Errors leave the output
and scheduler unchanged. Neither variant alters wake state or pending requests.
Use strictly increasing absolute frame indices and a due buffer sized for the
whole population. Missed deadlines coalesce to at most one evaluation per slot
per successful collection. Ordered selection returns ascending unique indices;
static direct selection explicitly uses bucket order. See
[BT11I5_PERIODIC_SCHEDULING.md](BT11I5_PERIODIC_SCHEDULING.md).

Sleep suppresses periodic eligibility, not execution state or explicit requests.
Wake does not automatically request an evaluation. Requests coalesce and are
consumed only on successful collection. The application must discover events,
collect during sleep, and decide whether sleeping is safe. There are no
asynchronous timers or worker threads inside Breeze. See
[BT11I6_EXPLICIT_WAKE.md](BT11I6_EXPLICIT_WAKE.md).

All scheduler calls, including membership inspection, require external serialization. Distinct
instances may be ticked in parallel if selected instances and output regions
are disjoint, shared tree data is immutable, and shared callbacks, allocator
resources, RNG state and trace sinks are appropriately synchronized. Join jobs
before destroying or modifying their inputs. The instance busy flag is not a
lock. Builder access and inspection of a mutating instance also require
external synchronization.

## Observability

Use [INSPECTION.md](INSPECTION.md) for snapshots, [TRACING.md](TRACING.md)
for synchronous execution events and [VISUALIZATION.md](VISUALIZATION.md) for
text and DOT formatting. Tracing is disabled by default. Inspect only quiescent
instances; the immutable tree can be inspected independently. The library does
not store a historical status for every node or a serialized event log.
