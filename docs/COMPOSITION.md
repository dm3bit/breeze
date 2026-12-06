# Subtree composition (BT10.1)

`breeze_builder_append_tree(builder, tree)` appends a finalized definition as
one complete child of the currently open composite/decorator, or as the root
of an empty builder. It does not consume the source or open a new frame for
the caller to close. Ordinary builder rules and sticky errors apply.

This initial increment supports sources with borrowed parameters and no node
metadata. Sources with owned parameters (including standard helpers using
copied parameters) or metadata fail with `BREEZE_ERROR_UNSUPPORTED_FEATURE`.
This explicit restriction avoids dangling pointers and silent metadata loss;
BT10.2 will extend ownership support. Borrowed callback parameters and clock
parameters must outlive all uses of the composed definition. Source definitions
can be destroyed immediately after a successful append, even before build.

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
