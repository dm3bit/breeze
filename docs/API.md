# Breeze 0.1.0 API guide

The public interface is `include/breeze.h`. This guide describes the V3 implementation; private layouts and symbols are not API commitments.

## Ownership and construction

A builder owns its mutable construction storage. Append nodes in preorder; close every composite or decorator with `breeze_builder_end`. Leaves do not require a closing call. A tree has one root; composites require at least one child, decorators exactly one. The current implementation limits depth to 128. A failed builder operation records a sticky error; inspect `breeze_builder_get_error` and reset or destroy the builder. `breeze_builder_build` returns an independently owned immutable tree, or NULL. It does not consume the builder. Reset retains builder capacity, not tree contents. Descriptors are copied, but parameter pointers and their pointees are borrowed.

Instances borrow a finalized tree and the optional application context. Destroy every instance before destroying its tree. Keep borrowed parameters valid while callbacks can use them, including during destruction. Multiple instances can share one immutable tree, but each has independent execution state. Contexts are application-owned; the library never frees them.

## Callbacks and action state

Conditions require a non-NULL boolean callback. Actions require a tick callback; enter and exit are optional. An action becomes active before enter, then ticks. RUNNING keeps it active, so later ticks do not call enter again. SUCCESS and FAILURE deactivate it before the corresponding exit callback. Cancellation deactivates it before calling exit with ABORTED. Each activation has at most one exit callback. Invalid callback status triggers whole-instance cancellation and an error, not a normal FAILURE.

For no application state, set both `state_size` and `state_alignment` to zero; callbacks receive NULL state. Otherwise specify the byte size and a nonzero power-of-two alignment not exceeding `_Alignof(max_align_t)`, typically `sizeof(T)` and `_Alignof(T)`. State is not automatically zeroed, nor cleared on completion or abort; initialize it before reading, normally in enter, on every activation as required by the application. Do not retain a state pointer past instance destruction. Context and parameters may be NULL if the callback supports that.

## Execution

`breeze_tick(instance, &status)` returns an error code separate from the root result. On error the output status is unchanged. Invalid arguments or busy-instance rejection do not start execution; errors during evaluation abort outstanding progress. Root terminal results allow a fresh activation on the next tick.

| Node | Behavior |
|---|---|
| Sequence | Advances on SUCCESS, stops on FAILURE or RUNNING. |
| Selector | Advances on FAILURE, stops on SUCCESS or RUNNING. |
| Memory composite | Resumes the running child on the next tick. |
| Reactive composite | Starts at the first child each tick; evaluates replacement before synchronously aborting a displaced running subtree. |
| Parallel ALL | Visits pending/running children in declaration order, caches terminal results, fails on first failure, succeeds when all succeed. |
| Parallel ANY | Same scheduling, succeeds on first success, fails when all fail. |
| Inverter | Exchanges SUCCESS and FAILURE, preserves RUNNING. |
| Succeeder / Failer | Overrides terminal result, preserves RUNNING. |
| Repeat(n) | Requires n successes, fails on first failure. |
| Retry(n) | Allows n total attempts, succeeds on first success. |

Repeat and Retry require positive limits, evaluate the child at most once per outer tick, and reset on terminal result or abort. Parallel is cooperative, not threaded: decisive results stop traversal immediately and abort remaining active descendants in declaration order; progress resets for the next activation.

`breeze_instance_abort` resets execution progress synchronously and interrupts active actions in declaration order. Repeated abort is safe. `breeze_instance_destroy` aborts before freeing storage, accepts NULL, and ignores a destroy request made on the same busy instance. Tick and abort reject same-instance reentry with `BREEZE_ERROR_BUSY`. Callbacks must return normally; do not use longjmp to escape them. Do not destroy the tree or invalidate borrowed objects from callbacks.

## Concurrency and memory

The library does not provide synchronization or worker threads. Concurrent use of one instance requires external synchronization, including access from callbacks. Distinct instances may share a finalized immutable tree provided its lifetime and all shared application data are synchronized by the caller. Do not mutate shared parameters concurrently without synchronization. Builder access is likewise caller-synchronized.

Tree definitions and instances allocate at construction; normal ticking and cancellation perform no library heap allocations. User callbacks may allocate. `breeze_tree_get_instance_memory_size` reports execution-state bytes including internal padding, not total allocation size or allocator overhead. Instance creation returns NULL on failure and does not expose a detailed allocation error. Builder creation can also return NULL. Tree build errors are available through the builder. No custom allocator, over-aligned application state, serialization, or asynchronous action scheduler is provided.
