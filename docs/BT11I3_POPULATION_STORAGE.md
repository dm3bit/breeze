# BT11I.3 — Population storage and traversal

## Decision

Reuse caller-owned instance storage from BT11. No new owning population object,
allocator, relocation policy or context layout. The application chooses dense
or sparse slots and owns membership, lifetime and synchronization. A new additive
query, `breeze_instance_get_storage_stride(tree)`, centralizes alignment rounding
and overflow checking. It does not allocate, construct or evaluate anything.
The interpreter and instance representation are unchanged from BT11I.2.

## Dense population

For one finalized tree, query stride and alignment once. Reject zero stride;
check `count <= SIZE_MAX / stride` before multiplying. Allocate storage with
suitable alignment (malloc suffices for the currently supported fundamental
alignments), and initialize each slot through `breeze_instance_init` with its
application-owned context. Track the successfully initialized prefix and destroy
only that prefix if initialization fails. Keep the tree, storage and contexts
stable until all instances have been destroyed. Do not realloc or memcpy live
instances. For an empty population no allocation or evaluation is required.

For a live dense slot i, `(breeze_instance_t*)(storage + i * stride)` denotes the
same object returned by initialization, where storage is an unsigned char pointer.
No separate instance-pointer array is required. Traverse `[first, end)` in index
order or divide it into disjoint blocks. Bounds and membership are application
responsibilities; never pass an uninitialized or destroyed slot to Breeze.
Different trees can have separate populations; heterogeneous storage is not
required to use this helper. Context arrays may have any application-defined
layout. Explicitly destroy all live slots before freeing storage or the tree.

`examples/dense_population.c` demonstrates 101 live instances in blocks of 16,
including the final partial block, ten evaluations per agent, exact cancellation
counts and prefix cleanup. The existing `examples/instance_pool.c` continues to
show sparse slot lifetime/reuse; its occupancy table is useful for that purpose.

## Parallel integration boundary

BT11I.4 can dispatch disjoint ranges of live instances or explicit lists of
instances to a job system, without a new storage owner. No parallel execution
is introduced here. Callbacks must be safe for the chosen concurrency model;
shared contexts, allocator state and other external resources require application
synchronization. No membership changes or destruction during execution. A range
must never evaluate the same instance simultaneously with another range.

## Validation and scope

The existing allocator tests use the checked stride query and test null trees,
stateless trees, aligned slots, isolation, padding preservation, and size/rounding
overflow. Both population examples are registered as CTest tests when examples
are enabled. The historical benchmark sources remain unchanged. No separate
performance gain is claimed: the production hot path and layout are unchanged,
and the new query is a construction-time convenience. Existing external-slot
performance evidence from BT11P.3 still applies as a reference, not as a new
measurement. Combined production performance is evaluated in later integration.
