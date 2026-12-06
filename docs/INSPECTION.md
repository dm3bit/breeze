# Tree inspection (BT9.1–BT9.2)

Include `breeze_inspect.h` and link the ordinary `breeze::breeze` target.
Inspection is a read-only operation on a live finalized tree. Node indices are
zero-based preorder positions, stable for that tree's lifetime, not persistent
IDs across rebuilt definitions. The root is index zero.

`breeze_tree_inspect_node(tree, index, &info)` returns a value snapshot (with an optional borrowed name), with no allocations,
callbacks or instance access. Lookup is O(1) without metadata and O(log M)
with M annotated nodes.
Invalid arguments return `BREEZE_ERROR_INVALID_ARGUMENT`; the output is
unchanged on errors. The public inspection enum is mapped explicitly from
private node types. Only read the configuration union member corresponding to
the returned kind: action state size/alignment, composite or parallel policy,
count for finite repetition/tick limits, or duration for time limits. Other
kinds have no configuration exposed. `has_state` describes local interpreter
storage, not whether the node is currently running. Action state size describes
application payload only, not activation flags or alignment padding.

For a node at index `i`, its subtree occupies `[i, info.subtree_end)`. Its direct
children can be visited by starting at `i + 1` and advancing to each child's
exclusive subtree end, stopping at the parent's end. A leaf has end `i + 1`.
For example:

```c
static breeze_error_t print_tree(const breeze_tree_t* tree, size_t index, unsigned depth)
{
    breeze_node_info_t info;
    breeze_error_t error = breeze_tree_inspect_node(tree, index, &info);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }
    printf("%*s%zu: kind=%d\n", (int)(depth * 2u), "", index, (int)info.kind);
    for (size_t child = index + 1; child < info.subtree_end;) {
        breeze_node_info_t next;
        error = breeze_tree_inspect_node(tree, child, &next);
        if (error != BREEZE_ERROR_NONE) {
            return error;
        }
        error = print_tree(tree, child, depth + 1u);
        if (error != BREEZE_ERROR_NONE) {
            return error;
        }
        child = next.subtree_end;
    }
    return BREEZE_ERROR_NONE;
}
```

Include `<stdio.h>` for this example. The traversal is O(N) without metadata and O(N log(M+1)) for M >= 1
annotated nodes, with stack depth
bounded by the tree depth limit. No parent table or extra node metadata is
needed. Independent readers may inspect the immutable tree concurrently while
its lifetime is externally protected. No synchronization is provided for
concurrent destruction.

Standard behaviors are ordinary actions or conditions; their semantic names
are not inferred from callback addresses or parameter pointers. User metadata
is described below. This API exposes neither callbacks nor parameter
objects, mutable state pointers, current action activation, last statuses or
historical execution information. These are separate observability concerns.

## Optional node metadata (BT9.2)

Call `breeze_builder_set_node_name(builder, "Patrol")` and/or
`breeze_builder_set_node_id(builder, 42)` immediately after appending a node.
Both target the most recently appended node, even after `breeze_builder_end()`;
annotate a composite before adding its children. Calling before appending any
node is a sticky invalid-structure error. Repeated calls replace the previous
value. NULL clears the name; an empty string is a valid name. Zero clears the
ID; all other uint64_t values are application-defined labels. IDs and names
need not be unique; applications that require stable unique IDs must assign
and validate them themselves. No ID lookup is provided in this increment.

Names are copied on assignment. Each successful build owns an independent
snapshot, valid until tree destruction, regardless of builder reset or reuse.
`breeze_tree_inspect_node` returns the name (a borrowed immutable string) and
ID, or NULL/zero for absent metadata. Do not free the returned string. An
inspection result containing a name must not outlive its tree if that name
will be accessed. Metadata is independent of callback parameters and does
not invoke callbacks. Standard behaviors can be named explicitly in the same
way as any other node; no automatic names are assigned.

The finalized tree stores a single optional sparse block of sorted entries
and copied strings. Unannotated trees allocate no block. Inspection is O(1)
without metadata, O(log M) with M annotated nodes. The tree header contains
one extra pointer; node and instance layouts are unchanged. There are no
metadata reads during tick or cancellation. Builder reset releases copied
names and retains vector capacity for reuse; destruction releases everything.
