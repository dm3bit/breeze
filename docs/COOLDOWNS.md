# Cooldown decorators

Cooldown and CooldownTime are native single-child decorators. Both begin
cooling only on child SUCCESS, propagate that SUCCESS, and return FAILURE
without evaluating the child while cooling. RUNNING continues normally;
FAILURE and interruption do not start a cooldown.

```c
breeze_builder_cooldown(builder, 3);
breeze_builder_action(builder, &attack);
breeze_builder_end(builder);

breeze_builder_cooldown_time(builder, 2.5, simulation_clock, NULL);
breeze_builder_action(builder, &attack);
breeze_builder_end(builder);
```

These are separate examples; each can be used as a root or appended to a
composite. As with other builder operations, check errors before using a tree.

## Evaluation-based cooldown

After a successful evaluation, Cooldown(N) rejects the next N visits to the
decorator. The following visit can evaluate the child again. A successful
child followed by Cooldown(2) produces SUCCESS, FAILURE, FAILURE, then another
child evaluation. N=0 imposes no delay. The counter advances only when the
decorator is actually evaluated, not on every root tick or rendered frame.
Any size_t value is accepted; counting down avoids overflow.

## Simulation-time cooldown

CooldownTime uses a caller-supplied breeze_clock_fn returning seconds. The
clock is sampled once per evaluation, including evaluations of a running child
and blocked evaluations. The cooldown starts at the sample taken immediately
before the child evaluation that returns SUCCESS (not at initial activation).
The child becomes eligible when now - started >= duration. Time spent without
evaluating this decorator counts. Use a finite nonnegative duration; zero
imposes no delay but still validates clock samples. Clock parameters are
borrowed for the lifetime of all definitions referencing them.

Samples must be finite, nonnegative, and nondecreasing within a running
activation or a completed cooldown. An invalid or backwards sample returns
FAILURE without evaluating the child. If the child is running, its subtree is
interrupted and the running time state is reset. If cooling, retain history
and the last valid sample, so invalid time cannot bypass the cooldown. A later
valid sample at or after the previous valid time can resume normal behavior.
When idle, a fresh activation may use a new valid time origin.

## Interruption versus full reset

Completed cooldown history survives internal subtree interruption, including
reactive preemption, timeout cancellation and Parallel short-circuit cleanup.
Interrupting a running child does not start a cooldown. Explicit instance
abort, destruction and runtime error recovery perform a full reset including
cooldown history. No clock provider is invoked during cancellation. Other
stateful nodes retain their previous reset behavior; active actions still
receive exactly one ABORTED exit in preorder.

Each instance owns its own history. No additional allocation is performed
while ticking. Existing node and instance headers are unchanged in the tested
x86-64 ABI. Tick-based state is 8 bytes and time-based state is 24 bytes on
that ABI, excluding surrounding alignment padding.

Cooldown does not schedule work, block a thread or enforce a wall-clock
limit on a callback. When placed in a selector, FAILURE permits fallback.
A memory sequence that has passed a successful cooldown does not revisit it
until its own execution semantics cause it to do so.
