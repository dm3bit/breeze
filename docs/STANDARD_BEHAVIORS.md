# Standard behaviors (BT8)

Include `breeze_std.h` in addition to `breeze.h`. The standard behaviors are
ordinary action and condition nodes, built into `breeze::breeze`; applications
that do not use them need not change their existing code. No additional runtime
node types, global state, or library allocations during ticking are introduced.

## Ownership

Configuration structs are copied when appended. Stack-local configurations may
be changed or discarded after the call. Each build owns an independent copy.
Nested parameter pointers are shallow-copied: their targets remain borrowed
and must stay alive while referenced.
Providers receive the application context of the instance being ticked, not the
builder or tree. Context and RNG ownership remain the application's responsibility.
All invalid builder configurations produce a sticky `BREEZE_ERROR_INVALID_ARGUMENT`.
As with the core builder, reset the builder to recover from a sticky error.

## Behavior contracts

| Helper | Result |
| --- | --- |
| `breeze_builder_wait_until` | SUCCESS when predicate is true, otherwise RUNNING. |
| `breeze_builder_wait_while` | SUCCESS when predicate is false, otherwise RUNNING. |
| `breeze_builder_random_chance` | SUCCESS or FAILURE, using a fresh draw each visit. |
| `breeze_builder_wait_time` | RUNNING until the requested duration has elapsed, then SUCCESS. |
| `breeze_builder_random_wait_time` | Select a duration once per activation, then behave like WaitTime. |

The predicate helpers invoke their predicate once per evaluation. They use no
application-defined persistent state; the normal Action activation flag still
applies. They do not call the predicate during cancellation or destruction.

Clock providers return finite, nonnegative simulation seconds. They must be
nondecreasing while an activation is running. A timed wait samples its clock
once per evaluation, including the first evaluation of an activation. It uses
elapsed time relative to the first sample, not wall-clock time or tick count.
Time that advances between ticks counts toward the interval. A zero duration
succeeds on the first evaluation with a valid time sample. Invalid or backwards
clock samples cause ordinary FAILURE, not a library error. On terminal completion
or cancellation, the next activation starts a new interval. Providers are not
called during construction or cancellation.

Random providers return a uniformly distributed `uint32_t` for the intended
probabilities. The helpers convert a draw to `u = draw / 2^32`. RandomChance
succeeds when `u < probability`, with the exact endpoints 0 and 1 requiring no
draw. Probabilities must be finite and in [0, 1]. The discrete generator limits
probability resolution to 2^-32. RandomWaitTime interpolates between finite,
nonnegative ordered bounds using `u`; rounding may produce the upper endpoint.
Equal bounds need no draw. A random duration is selected only on the first
valid clock sample of each activation, and retained until completion or abort.
The clock and random callbacks are required even for zero durations, endpoint
probabilities and equal bounds, although the RNG is not invoked in those cases.

A reactive composite may evaluate RandomChance repeatedly and displace a running
branch when its result changes. Use a memory composite if the decision should
be retained while a later child is running.

## Example

```c
#include <breeze_std.h>

typedef struct {
    double simulation_time;
    bool animation_finished;
    bool door_blocked;
    uint32_t rng;
} agent_t;

static bool animation_finished(void* context, const void* parameters)
{
    (void)parameters;
    return ((agent_t*)context)->animation_finished;
}

static bool door_blocked(void* context, const void* parameters)
{
    (void)parameters;
    return ((agent_t*)context)->door_blocked;
}

static double simulation_time(void* context, const void* parameters)
{
    (void)parameters;
    return ((agent_t*)context)->simulation_time;
}

/* Example deterministic PRNG, not for cryptographic use. */
static uint32_t next_random(void* context, const void* parameters)
{
    (void)parameters;
    agent_t* agent = context;
    /* A full-period 32-bit LCG. Each agent owns its seed. */
    agent->rng = agent->rng * UINT32_C(1664525) + UINT32_C(1013904223);
    return agent->rng;
}

static const breeze_std_predicate_t animation = {
    .predicate = animation_finished,
};
static const breeze_std_predicate_t obstruction = {
    .predicate = door_blocked,
};
static const breeze_std_wait_time_t pause = {
    .duration = 0.5,
    .clock = simulation_time,
};
static const breeze_std_random_wait_time_t random_pause = {
    .minimum = 1.0,
    .maximum = 3.0,
    .clock = simulation_time,
    .random = next_random,
};
static const breeze_std_random_chance_t chance = {
    .probability = 0.25,
    .random = next_random,
};

static bool append_behavior(breeze_builder_t* builder)
{
    return breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY) &&
        breeze_builder_wait_until(builder, &animation) &&
        breeze_builder_wait_time(builder, &pause) &&
        breeze_builder_succeeder(builder) &&
        breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY) &&
        breeze_builder_random_chance(builder, &chance) &&
        breeze_builder_random_wait_time(builder, &random_pause) &&
        breeze_builder_end(builder) &&
        breeze_builder_end(builder) &&
        breeze_builder_wait_while(builder, &obstruction) &&
        breeze_builder_end(builder);
}
```

The application updates `agent_t.simulation_time` from its own simulation clock
before ticking the instance. Initialize each agent's RNG seed deliberately.
The example waits for animation completion, pauses, optionally waits a random
interval with probability 0.25, and then waits for an obstruction to clear.
Succeeder turns a failed chance into a successful skip, while preserving RUNNING.
