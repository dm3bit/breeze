# BT11 — Allocator contract and definition allocation

`breeze_allocator.h` defines a C17 allocator descriptor. BT11.1 introduced
its contract, default adapter and descriptor validation. BT11.2 routes all
builder and finalized-tree allocations through independently selected
allocators. Instance allocation still uses the standard C allocator.

```c
breeze_allocator_t allocator = breeze_allocator_default();
```

The descriptor is returned by value. It contains a borrowed context and three
required callbacks: allocate(context, size), reallocate(context, pointer,
old_size, new_size), deallocate(context, pointer, size). The default adapter
uses malloc, realloc and free. Validation checks callback presence only.

## Callback contract

- Sizes are positive. Pointers supplied to resize or release are non-NULL
  and belong to that allocator. Breeze skips NULL releases and uses allocate
  for initial storage.
- Successful storage meets the C malloc fundamental-alignment contract for
  objects fitting the requested size. Extended alignment is not supported.
- Allocate returns NULL on failure. Resize preserves the first
  min(old_size, new_size) bytes; NULL on failure leaves the original block
  valid. On success only the returned pointer may be used.
- Resize and release receive exact requested sizes, not allocator-rounded
  usable sizes. This supports counting allocators, arenas and size-class pools.
- Callbacks return normally, without throwing or longjmp. Shared allocator
  state requires application synchronization. Callbacks must not reenter
  operations on an object being allocated, resized or destroyed.
- Allocator context and referenced resources must remain valid until all
  allocations made with them are released. Descriptors may be copied by value;
  copying does not clone the underlying allocator state.

An arena can implement resize by allocating a new block and copying the
preserved bytes, and release as a logical no-op, provided its backing memory
remains valid until the last object is destroyed. Pool implementations can
use requested sizes to choose the correct size class. Both must still obey
alignment and failure semantics.

## BT11.2 — Independent allocation domains

```c
breeze_builder_t* builder =
    breeze_builder_create_with_allocator(&temporary_allocator);
if (!builder) {
    /* Invalid descriptor or allocation failure. */
    return;
}

/* Construct the definition, checking the sticky builder error. */
breeze_tree_t* tree =
    breeze_builder_build_with_allocator(builder, &persistent_allocator);
breeze_builder_destroy(builder);

/* Use tree only if construction succeeded. Destroy instances before tree. */
breeze_tree_destroy(tree);
```

The descriptor is copied by value when creating each builder or tree; the
context and any resources referenced by it are borrowed. The caller can
modify or discard the descriptor variable after the call, but must preserve
the allocator context until the associated object and allocations are gone.
Callbacks must not reenter operations on objects currently being allocated,
resized or destroyed.

The original `breeze_builder_create()` and `breeze_builder_build()` select
the default allocator independently. In particular, ordinary build on a
custom builder does **not** inherit that builder's allocator. The explicit
allocator APIs require a non-NULL complete descriptor. Invalid builder
creation returns NULL; invalid build sets sticky INVALID_ARGUMENT (unless
an earlier sticky error already exists). Allocation failure during
construction or finalization sets OUT_OF_MEMORY and preserves the existing
reset-before-reuse contract. Creation of the builder itself returns NULL
on failure.

| Storage | Allocator |
| --- | --- |
| Builder object, node and metadata vectors | Builder |
| Temporary names and copied parameter records/payloads | Builder |
| Finalized tree header and immutable node array | Definition |
| Sparse stateful-node index | Definition |
| Packed owned parameters and metadata | Definition |
| Execution instance | Standard C allocator (until BT11.3) |

Initial vector storage uses allocate; subsequent growth uses reallocate
with the old and new requested capacities in bytes. A failed resize leaves
the original vector and capacity intact. Reset releases temporary names
and copied parameters but retains the builder object and vector capacity,
so the builder allocator's backing storage must not be reset while the
builder remains alive. Destruction releases those retained allocations.
String release sizes include the terminating NUL, including empty names.
Tree destruction releases exact requested sizes, including packed storage
headers, descriptors and padding. Absent allocations are never released.

Finalization does not consume the builder. Multiple builds may choose
independent allocators; each tree owns its own finalized storage. Failure
cleans up partially finalized tree allocations in the definition's allocator
without releasing the builder's temporary data. Composition copies into the
destination builder's allocator, then finalization copies into the chosen
definition allocator. Source-owned bytes and names need not survive successful
append. Borrowed parameters and nested pointers retain their original
lifetime requirements, even if their targets reside in another arena.

### Storage and runtime trade-offs

One descriptor is stored at the end of the private builder and tree
structures, including for default allocation. On the tested x86-64 platform
this adds 32 bytes per builder and per shared tree (tree header 72 -> 104
bytes), but leaves all earlier tree field offsets, the 72-byte node record,
the 32-byte tracing-disabled instance header and instance state unchanged.
No allocator descriptor is stored in an instance yet. Allocation callbacks
are not invoked by ordinary ticking. Construction and destruction now use
callback dispatch even for the default adapter; its performance will be
measured during BT11 acceptance rather than assumed equivalent.

### Verification

`test_builder_allocator` uses independent size-checking trackers with
forced-moving resize, initial storage poisoning and failure injection.
It covers independent descriptor copies, reset and reuse, repeated builds,
custom/default combinations, cross-domain composition, exact size accounting,
and a mixed named/owned 61-node fixture. All 168 observed builder allocation
positions (including creation) and five definition finalization positions
are independently failed. The selected fixture exercises both direct cleanup
and reset/reuse, but not every possible allocation sequence. No Linux linker
wrapping is needed for these tests; the earlier default-allocator OOM suite
is retained. All domains finish with zero live tracked allocations.

## Earlier integration plan (BT11.2)

BT11.3: custom instance allocation. Preserve the existing default 32-byte
header and requested allocation sizes on the tested x86-64 layout if possible.
Investigate optional allocation metadata or explicit caller-owned storage;
do not add unconditional allocator descriptors before verifying alternatives.
Destruction must use the originating allocator and finish outstanding
lifecycle callbacks before releasing memory.

BT11.4–6: further cross-domain failure and ownership tests, arena/pool examples,
performance and layout acceptance. No mutable global allocator. No allocation
callbacks during ordinary ticking. These were the integration objectives at BT11.2.

## Instance allocation (BT11.3)

Instances have three independent storage modes:

- `breeze_instance_create(tree, context)` continues to use one malloc and free.
- `breeze_instance_create_with_allocator(tree, context, &allocator)` copies the
  complete allocator descriptor into a fundamentally aligned allocation prefix.
  One allocation includes prefix, instance header and state; destruction passes
  the original pointer and exact requested size to the copied allocator. No
  resize is needed. The allocator context must outlive destruction. An invalid
  descriptor, layout overflow or allocation failure returns NULL.
- `breeze_instance_init(tree, context, storage, size)` uses caller-owned storage
  and performs no library allocation. Query required bytes and alignment via
  `breeze_instance_get_storage_size` and `breeze_instance_get_storage_alignment`.
  The size query returns zero for NULL or overflow; alignment returns zero for
  NULL. Storage must be writable, aligned, nonoverlapping with live objects,
  and have no declared type (e.g. malloc-backed storage or a pool carved from
  such storage). A declared character array is not a portable substitute under
  C17 effective-type rules. The storage remains stable for the instance lifetime.
  Invalid initialization arguments do not write to storage. Extra bytes beyond
  the required size are not used. For pool slots, round the stride up to the
  queried alignment, checking arithmetic for overflow. Query sizes again if
  the tree or tracing build configuration changes.

All modes use `breeze_instance_destroy`: outstanding actions are cancelled,
trace reset/exit events are delivered when enabled, and the instance lifetime
ends. External storage is not released; its owner can then recycle or free it.
Do not use or destroy an instance again after destruction; initialize a fresh
instance before reusing external storage. Never initialize over a live instance.
As before, same-instance destruction from a busy callback is ignored. Allocator
callbacks must not reenter or destroy the object whose storage is being acquired
or released. The tree and application context remain borrowed. Action payloads
remain uninitialized until application code initializes them; trace sinks start
unset in a fresh instance.

The ownership tag is an unsigned char appended after the existing busy flag.
On the tested x86-64 ABI it occupies existing padding (32-byte instance header
without tracing, 48 bytes with tracing). Custom allocator instances have a
separate fundamentally aligned prefix (32 bytes on this ABI). External and
ordinary instances have no prefix. No new ownership checks occur in ticking or
cancellation. Exact layout is ABI-dependent, and custom allocation adds prefix
storage even if the supplied descriptor is the default adapter.

## Cross-domain ownership verification (BT11.4)

The existing tracking-allocator tests now also fail each observed allocation
in the second append of a 61-node owned/named source and each allocation in
finalizing the resulting 123-node definition. The source, destination builder
and destination definition use independent tracking allocators. Every failure
is exercised with both immediate destruction and reset/reuse. The tests check
sticky errors, exact allocation/release sizes, moving resize, source execution
and unchanged source allocation accounting. On the tested build there are 123
second-append positions and five finalization positions (256 failure cases
including both cleanup paths). The earlier root-append and builder-construction
failure tests remain in place.

A deterministic 24-agent population runs for 12 rounds (288 ticks, 90 instance
lifetimes including replacements). Default, custom and caller-owned instances
coexist, with six slots destroyed per nonfinal round and all remaining instances
released at the end. The source tree and construction builder are destroyed
before the simulation. Each replacement has a fresh application context state
and generation marker in its action payload. The custom instance allocator
fails the next request before each successful custom creation, including when
other instances are live. The tracker checks that the failed request leaves
existing allocations intact, that ticking does not change custom allocation
counts, and that destruction finishes cancellation and, when enabled, reset
and action-exit trace events before the custom deallocation callback. External
slot guards are checked after destruction. Every tracking domain ends empty.

The existing Linux non-LTO linker-wrapped test additionally injects failure
into default and default-adapter custom instance creation. It observes zero
malloc/realloc calls during external initialization, 16 ticks per ownership
mode, explicit abort and destruction of a running instance. This is evidence
for the selected two-action Parallel fixture, not an exhaustive proof of all
possible callback paths. The wrapper tests use allocation-free application
callbacks; application allocations are outside the library contract. The
portable tracking tests do not depend on linker wrapping.

No production allocation or execution implementation changes are required
by this increment. Benchmarks and broader platform checks remain deferred.

## Arena and instance pool examples (BT11.5)

Two standalone, application-side examples use only the public allocation APIs.
They are registered as `example_arena` and `example_instance_pool` in CTest.
Their checks remain enabled in Release builds.

* `breeze_arena` uses two malloc-backed 64 KiB bump arenas. Each allocation
  is aligned to `_Alignof(max_align_t)`; resize allocates a new block, copies
  the preserved bytes and logically releases the old block. Failed resize
  preserves the original block. Release updates live counts but does not
  reclaim physical space until reset. Reset is refused while allocations
  remain live. The example builds a 41-node named subtree with copied
  parameters, composes it twice into an 83-node persistent definition,
  destroys the source and builder, poisons and reuses the temporary arena,
  and successfully inspects and executes the persistent definition. It also
  exercises capacity failure and failed resize. The live counters are
  illustrative accounting, not a general-purpose pointer validator.
* `breeze_instance_pool` uses one contiguous malloc-backed slot buffer and
  two separately allocated bookkeeping arrays (free-slot stack and live
  instance pointers). It checks storage-size, alignment and multiplication
  arithmetic before allocation. Acquire and release use constant-time slot
  bookkeeping and no additional heap allocation by the pool. The example
  runs 64 agents for 16 rounds (1,024 ticks and 304 lifetimes), verifies
  generation-specific state and cancellation before slot reuse, and rejects
  exhaustion, invalid capacities and duplicate release of a vacant slot.
  Slots are tied to one immutable tree and must be released outside callbacks.
  Slot indices are not generation-safe handles: a stale index after reuse
  can refer to a different live instance. Applications needing that guarantee
  should add generation-checked handles. The example is single-threaded.

Both examples destroy instances before definitions and destroy allocated
objects before resetting or freeing their arenas. Neither introduces new
library APIs or production dependencies. Arena peak/used bytes include
alignment and abandoned resize blocks; live bytes count requested sizes only.
The pool backing-size report excludes its two bookkeeping arrays. Neither
example is a performance benchmark.

Run from a configured build with examples and tests enabled:

```sh
cmake --build build/debug --parallel
ctest --test-dir build/debug -R 'example_arena|example_instance_pool' --output-on-failure
./build/debug/examples/breeze_arena
./build/debug/examples/breeze_instance_pool
```
