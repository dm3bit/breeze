# BT11.1 — Allocator contract

`breeze_allocator.h` defines a C17 allocator descriptor. This increment
introduces the contract, default adapter and descriptor validation; it does
**not** route builder, tree or instance allocations through custom allocators.
Existing creation/destruction functions are unchanged.

```c
breeze_allocator_t allocator = breeze_allocator_default();
```

The descriptor is returned by value. It contains a borrowed context and three
required callbacks: allocate(context, size), reallocate(context, pointer,
old_size, new_size), deallocate(context, pointer, size). The default adapter
uses malloc, realloc and free. Validation checks callback presence only.

## Callback contract

- Sizes are positive. Pointers supplied to resize or release are non-NULL
  and belong to that allocator. Future call sites must skip NULL releases
  and use allocate for initial storage.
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

## Planned integration (not implemented in BT11.1)

BT11.2: independent builder and finalized-tree allocator selection, descriptor
ownership, exact size accounting for temporary and persistent allocations,
composition across allocation domains and cleanup on every failure path.
Existing APIs retain their default behavior. Prefer descriptor copies over
borrowing the descriptor itself. Keep allocator metadata out of node records.

BT11.3: custom instance allocation. Preserve the existing default 32-byte
header and requested allocation sizes on the tested x86-64 layout if possible.
Investigate optional allocation metadata or explicit caller-owned storage;
do not add unconditional allocator descriptors before verifying alternatives.
Destruction must use the originating allocator and finish outstanding
lifecycle callbacks before releasing memory.

BT11.4–6: failure and cross-domain ownership tests, arena/pool examples,
performance and layout acceptance. No mutable global allocator. No allocation
callbacks during ordinary ticking. These are integration objectives, not
features supplied by the current adapter.
