# Subtree composition (BT10.3)

`breeze_builder_append_tree(builder, tree)` appends a finalized definition as
one complete child of the currently open composite/decorator, or as the root
of an empty builder. It does not consume the source or open a new frame for
the caller to close. Ordinary builder rules and sticky errors apply.

Owned action, condition and utility parameter bytes (including standard helper
configurations), names and application IDs are independently copied at append.
Internal weighted-selector weights and utility callbacks are preserved. The
weight or utility of the newly appended subtree as a child of an external
selector is configured separately on that parent.
Borrowed callback parameters, nested pointers in copied objects and clock
parameters retain their original lifetime requirements. The copy is shallow,
not a recursive copy of arbitrary application object graphs. Source definitions
can be destroyed immediately after a successful append, even before build.
Names and IDs are preserved exactly, including empty names and duplicate IDs.

Finalized owned parameters now have a sparse sorted index of (node index, byte
size) records before the max_align_t-aligned payload in the same allocation.
No pointer-range ownership inference is used. Borrowed-only action/condition trees allocate no packed ownership block.
Utility parameter copies are owned through the utility metadata table.
The existing owned_parameters_size accounting includes the index and padding.
Composition walks ownership and metadata records in preorder using monotonic
cursors, so traversal is linear in nodes and records, plus bytes copied.

The builder replays preorder topology using normal append/end operations.
Finalization recalculates state offsets, Parallel child counts and the
stateful-node index. Repeated copies have independent execution state. No
runtime subtree references, new node kinds or execution branches are added.
The last appended node for metadata annotation is the final preorder node of
the copied subtree, not its root.

Composition takes O(N) amortized time for N source nodes; traversal stack depth
is bounded by the tree depth limit. A failed append can leave partial builder
contents, but the sticky error prevents building or continuing until reset.
Reset or destroy releases all builder allocations as usual. The API does not
promise transactional rollback. No application callbacks are invoked.

```c
breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE);
breeze_builder_append_tree(builder, combat);
breeze_builder_append_tree(builder, patrol);
breeze_builder_end(builder);
breeze_tree_t* tree = breeze_builder_build(builder);
```

Check all returned values (or the sticky builder error) in real applications.

## Structural limits and failure recovery (BT10.3)

Depth counts nodes on the longest root-to-leaf path, including both endpoints.
A two-level subtree fits beneath 126 open decorators (128 levels total), but
not beneath 127. A complete maximum-depth definition can be appended as a
root. Ordinary decorator arity and single-root rules still apply. The builder
can encounter a depth error partway through copying an otherwise valid source.

State offsets and aggregate size are validated again at finalization. Even if
each source definition has a valid state layout, combining them can overflow
`size_t`. Such a build fails with `BREEZE_ERROR_OVERFLOW` and leaves a sticky
builder error. No large instance allocation is required to exercise this case.

The composition tests cover 128/129-level boundaries, a 1,171-node definition
with 1,161 owned parameters and metadata entries, and aggregate state-size
overflow. They check remapped topology, metadata indices, parameter alignment,
Parallel arity and execution. The actual maximum representable node count is
not exercised by constructing billions of nodes.

The Linux GNU-compatible linker-wrapping suite counts malloc/realloc calls on
a successful composition, then independently fails each observed allocation
position using a fresh builder. It covers a 61-node mixed source appended as a
root and as a second child beneath Parallel, plus finalization of two copies.
Each position is tested with direct destruction and reset/reuse. Allocation
failure must be sticky; subsequent build must fail and source definitions must
remain inspectable and executable. The finalization sweep covers the tree
header, node array, stateful index, packed owned parameters and metadata block.
The sweep is exhaustive for these fixtures, not for every possible allocation
sequence or platform. Linker wrapping is excluded in LTO builds as before.

No production implementation changes are required by this increment.

## Differential execution verification (BT10.4)

`test_compose_equivalence` compares a directly built named advanced guard with
an independently assembled five-branch guard, copied again through a second
composition generation. Source definitions are destroyed before destination
finalization. Two deterministic 20-tick scenarios exercise successful and
unsuccessful special-attack selection, patrol waits, retreat timeout, reactive
preemption, cooldown retention and explicit resets.

A separate Parallel ALL fixture compares two direct copies of a stateful
CooldownTime/TimeoutTime/Repeat/Timeout branch with two composed copies over
14 ticks, including terminal success, cooldown blocking, timeout, reset and
invalid callback status recovery. It compares ordered application callback
records, including clock reads, and checks cooldown history in both copies.

Each pair compares definition topology, configuration, metadata, total instance
state size, root status/error, semantic local-state snapshots, Parallel child
caches and (when enabled) ordered trace events. Comparisons use meaningful
fields, not raw struct bytes, padding or pointer addresses. Timed fields are
compared only when meaningful under the inspection contract. The guard tests
also compare application lifecycle counters and random draw counts. These are
bounded deterministic differential tests, not exhaustive or independent proofs
of interpreter correctness; both versions use the same runtime.

## Modular archetype example (BT10.5)

See [MODULAR_GUARD.md](MODULAR_GUARD.md) for the reusable behavior library,
three composed archetypes, deterministic simulation and DOT export commands.
