# Subtree composition (BT10.2)

`breeze_builder_append_tree(builder, tree)` appends a finalized definition as
one complete child of the currently open composite/decorator, or as the root
of an empty builder. It does not consume the source or open a new frame for
the caller to close. Ordinary builder rules and sticky errors apply.

Owned action and condition parameter bytes (including standard helper
configurations), names and application IDs are independently copied at append.
Borrowed callback parameters, nested pointers in copied objects and clock
parameters retain their original lifetime requirements. The copy is shallow,
not a recursive copy of arbitrary application object graphs. Source definitions
can be destroyed immediately after a successful append, even before build.
Names and IDs are preserved exactly, including empty names and duplicate IDs.

Finalized owned parameters now have a sparse sorted index of (node index, byte
size) records before the max_align_t-aligned payload in the same allocation.
No pointer-range ownership inference is used. The tree header and node records
are unchanged in size; borrowed-only trees allocate no ownership block.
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
