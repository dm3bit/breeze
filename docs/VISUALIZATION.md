# Visualization

`breeze_visualize.h` provides read-only text and Graphviz DOT formatting of
finalized definitions and quiescent instances. It works with tracing enabled
or disabled, and uses only the public inspection interfaces. Graphviz is an
optional external tool, not a library or build dependency.

## API

```c
#include <breeze_visualize.h>
#include <stdio.h>

static bool write_file(void* context, const char* data, size_t size)
{
    return fwrite(data, 1, size, context) == size;
}

/* After a successful tick, or at another quiescent point: */
/* breeze_instance_visualize(instance, BREEZE_VISUALIZE_TEXT,
 *     write_file, stdout); */
/* breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT,
 *     write_file, stdout); */
```

Both functions return `breeze_error_t`. A writer returning false stops output
immediately and produces `BREEZE_ERROR_WRITE_FAILED`. Output can be partial on
failure; there is no rollback. Check `fflush`/`fclose` separately for buffered
I/O errors. Null inputs and unknown formats are rejected before output, as is
instance visualization during a tick or cancellation (`BREEZE_ERROR_BUSY`).

The writer receives borrowed byte chunks, not NUL-terminated strings. A chunk
is valid only during the callback; chunks can split UTF-8 sequences. The
writer must not mutate, tick, abort or destroy the inspected objects. Keep
objects alive and externally synchronize all access for the complete call,
including callbacks. Visualization does not lock the instance or make a
copy of the entire tree. It does not invoke behavior callbacks, clock providers,
random providers or the execution trace sink.

## Example

```sh
cmake -S . -B build/visualize -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build/visualize --parallel
./build/visualize/examples/breeze_visualize
./build/visualize/examples/breeze_visualize --dot > combat.dot
dot -Tsvg combat.dot -o combat.svg
```

Actual text output:

```text
[0] MemorySequence "Combat" | running child=1
  [1] Parallel ALL "PrepareAttack" | children=2 [current child]
    [2] Condition "EnemyVisible" [cached SUCCESS]
    [3] Timeout(5) "AttackBudget" | evaluated=1 [cached RUNNING]
      [4] Action "Attack" | active
```

DOT uses preorder indices for graph identifiers (`n0`, `n1`, ...), so duplicate
application IDs and names do not merge vertices. `ordering=out` requests sibling
order preservation. Active actions are shaded green. Composite cursor and
Parallel cache information appear as incoming edge labels. Names are quoted;
quotes, backslashes and ASCII control characters are escaped. Non-ASCII name
bytes are preserved; use UTF-8 names for Graphviz. Numeric formatting follows
standard C printf formatting and the caller's current locale. Text indentation
uses spaces rather than requiring a Unicode-capable terminal.

## What the display means

- The definition view reports kind, policies, limits, optional name and ID,
  and nonzero application action-state size/alignment. Weighted-selector
  edges display weights; utility selectors display their memory/reactive policy.
- The instance view additionally reports retained action activation, composite
  cursors, Parallel caches, repetition/timeout progress and cooldown history.
- Cached SUCCESS/FAILURE/RUNNING is a Parallel parent's retained child result,
  not a global historical status for the child. A reset cache is PENDING.
- A timed decorator shows observed elapsed time based on stored samples. A
  retained cooldown may already have expired since its last evaluation.
- An inactive action may have succeeded, failed, been cancelled, or never run.
- Standard behaviors remain ordinary actions/conditions; names are optional,
  and private parameters are not interpreted by the visualizer.

The formatter does not consume tracing events. Historical statuses, event
ordering, timelines and application-specific state require an application-side
trace collector or separate tooling. This is intentionally not a live debugger.

## Cost and limits

The formatter has no explicit heap allocation and writes incrementally using
bounded stack buffers. It does not impose tree, node or instance storage
requirements or modify the runtime dispatch. A writer or the C library may
allocate internally. Traversal visits every node and direct edge once; named
metadata lookup costs O(log M) per node for M annotated nodes. Text output also
requires indentation proportional to node depth. Name processing is linear in
name length. Recursion is bounded by Breeze's validated tree depth limit.
The writer must concatenate chunks in order; do not assume one chunk per line.

The new Unity test suite and example are built with the existing test/example
options. Graphviz itself is not required to run CTest.
