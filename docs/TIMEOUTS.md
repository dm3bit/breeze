# Timeout decorators

Both decorators have exactly one child and use the normal builder/end API.
They return ordinary `BREEZE_FAILURE` when a limit is reached, and reset
progress on terminal completion, explicit abort, preemption or tick error.
They do not change `breeze_tick` or the action callback interface.

## Evaluation budget

```c
breeze_builder_timeout(builder, 3);
breeze_builder_action(builder, &action);
breeze_builder_end(builder);
```

The budget counts evaluations of the decorator's direct child, not frames,
individual descendants, or ticks during which the decorator is not visited.
A positive limit is required. With a continuously running child, the first
two evaluations return RUNNING; the third invokes the child, then cancels
its subtree and returns FAILURE. A terminal child result on the third
evaluation is propagated normally instead. A child evaluated once can itself
visit multiple descendants (e.g. Parallel or Sequence).

## Simulation time

```c
static double simulation_clock(void* context, const void* parameters)
{
    (void)parameters;
    return ((agent_t*)context)->simulation_time;
}

/* Inside a builder function: */
breeze_builder_timeout_time(builder, 2.5, simulation_clock, NULL);
breeze_builder_action(builder, &action);
breeze_builder_end(builder);
```

The duration is finite and nonnegative; the clock callback is required. The
clock and duration are copied by value, while the optional clock parameter
object is borrowed for the lifetime of the builder and resulting trees.
The `breeze_clock_fn` type is shared with standard timed actions via the
compatible `breeze_std_clock_fn` alias.

The first evaluation samples the starting time. Each subsequent evaluation
samples exactly once **before** ticking the child. At elapsed time greater
than or equal to the duration, the decorator cancels any outstanding child
progress and returns FAILURE without evaluating that child. Zero duration
never activates the child. Paused simulation time does not advance the limit;
time between evaluations counts if the supplied clock advances. The timeout
is cooperative: it cannot interrupt a blocking callback, and it does not
resample after the child returns.

Clock samples must be finite, nonnegative and nondecreasing within an
activation. Invalid or backwards samples cause ordinary FAILURE and cancel
outstanding child progress. A new activation can start at a different valid
time. Clock callbacks are not invoked during construction, abort or destruction.

## Lifecycle and state

A timeout cancels the entire child subtree through the existing cancellation
module. Active actions receive ABORTED exactly once in preorder; cached
Parallel results, composite cursors and repetition progress are reset even
if no actions remain active. Normal terminal results are propagated without
an additional cancellation. Errors from child evaluation propagate through
normal root-level error recovery (output status is unchanged on error).

Each timeout stores its own state in the instance's existing aligned state
region. On typical x86-64 systems the tick state is 8 bytes and the timed state
is 24 bytes, before any layout padding. Existing node and instance headers
are not expanded by the new union members on the tested ABI. No extra heap
allocation is required during ticking or cancellation.

The timeout is not a cooldown: a subsequent visit after failure starts a
fresh activation. It does not preserve a history of past activations.
