# Unbounded repetition

The three decorators each require exactly one child. Open with the builder
function, append a child subtree, then close with `breeze_builder_end()`.

| Builder function | Child SUCCESS | Child FAILURE | Child RUNNING |
|---|---|---|---|
| `breeze_builder_repeat_forever` | RUNNING | FAILURE | RUNNING |
| `breeze_builder_repeat_until_failure` | RUNNING | SUCCESS | RUNNING |
| `breeze_builder_retry_until_success` | SUCCESS | RUNNING | RUNNING |

Each visit evaluates the child exactly once, unless an ancestor prevents the
visit. An immediately terminal child is not evaluated again until the next
visit. There is no synchronous retry loop. A running child continues normally;
a terminal child can activate again on the next visit. The child receives its
actual terminal exit reason, even when the decorator maps the result differently.
Runtime errors propagate unchanged; the ordinary instance error-reset contract
applies. These decorators require no local execution state or iteration counter.
Existing finite Repeat and Retry retain their original semantics and counters.

Cancellation of an enclosing subtree still cancels running descendants and
resets unfinished progress. Completed cooldown history survives internal subtree
interruption; explicit instance abort and error recovery clear it. Repetition
itself does not erase a child's behavioral history. In particular, wrapping a
cooldown with RepeatForever can terminate the repetition when the cooldown
returns FAILURE. Use an appropriate alternative policy if this is not desired.

## Retrying with a bound

```c
breeze_builder_timeout(builder, 10);
breeze_builder_retry_until_success(builder);
breeze_builder_action(builder, &try_acquire);
breeze_builder_end(builder);
breeze_builder_end(builder);
```

Each root tick permits one attempt (assuming the subtree is reached). The
outer timeout limits the number of evaluations. For a time limit, use
`breeze_builder_timeout_time` with an application clock. A decorator cannot
interrupt a blocking callback; execution is cooperative.

## Continuous patrol

Use RepeatForever around a memory sequence of patrol actions and a waiting
behavior. Any child failure ends the repetition with FAILURE, so an enclosing
selector can choose an alternative. RepeatForever means unbounded successful
repetitions, not ignoring failures. To repeat regardless of terminal outcome,
wrap the child in Succeeder before placing it beneath RepeatForever.
