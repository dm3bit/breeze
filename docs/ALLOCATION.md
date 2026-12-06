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

## Remaining integration

BT11.3: custom instance allocation. Preserve the existing default 32-byte
header and requested allocation sizes on the tested x86-64 layout if possible.
Investigate optional allocation metadata or explicit caller-owned storage;
do not add unconditional allocator descriptors before verifying alternatives.
Destruction must use the originating allocator and finish outstanding
lifecycle callbacks before releasing memory.

BT11.4–6: further cross-domain failure and ownership tests, arena/pool examples,
performance and layout acceptance. No mutable global allocator. No allocation
callbacks during ordinary ticking. These are future integration objectives.
