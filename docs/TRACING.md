# Optional execution tracing (BT9.4)

Tracing provides historical execution events, distinct from the definition and
quiescent instance snapshots in `breeze_inspect.h`. The library does not retain
an event history or a last-status array.

## Build configurations

`BREEZE_ENABLE_TRACE` is a CMake option, OFF by default. Both configurations
expose `breeze_trace.h` and the same public tracing functions. Query
`breeze_trace_supported()` before installing a sink. In an OFF build,
installing a non-null sink returns `BREEZE_ERROR_UNSUPPORTED_FEATURE`; detaching
is permitted. Null instances return `BREEZE_ERROR_INVALID_ARGUMENT`, and busy
instances return `BREEZE_ERROR_BUSY` in either configuration.

```sh
cmake -S . -B build/trace -DBREEZE_ENABLE_TRACE=ON \
    -DBREEZE_BUILD_TESTS=ON -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build/trace --parallel
ctest --test-dir build/trace --output-on-failure
```

The enabled build adds two pointers to each private instance header, even for
instances without a sink. The enabled runtime performs sink checks; it is not
intended to be identical in performance to the disabled build. Do not mix
objects compiled with different private instance layouts. The CMake target
propagates the tracing definition to consumers of private headers. For manual
builds, use the same setting in all translation units.

## Event sink

```c
#include <breeze_trace.h>
#include <stdio.h>

static void on_event(
    const breeze_instance_t* instance,
    const breeze_trace_event_t* event,
    void* context
)
{
    (void)instance;
    (void)context;
    if (event->kind == BREEZE_TRACE_NODE_RESULT &&
        event->error == BREEZE_ERROR_NONE) {
        printf("node %zu: status %d\n", event->index, (int)event->status);
    }
}
```

Attach to a quiescent instance using
`breeze_instance_set_trace(instance, on_event, context)`. A NULL sink detaches.
The sink and context are per-instance; the context is borrowed and must remain
valid until detachment or until destruction returns. Attachment does not
synthesize events for an already active tree. An application can copy events
into a preallocated array/ring buffer or forward them to its own tools.

The sink is synchronous, runs on the calling thread and receives an event
pointer valid only for the duration of that call. Copy the record if retaining
it. The instance is busy during every notification; same-instance tick,
abort, tracing attachment and state inspection are rejected, and destruction
is ignored under the existing busy guard. Immutable definition inspection is
allowed. Do not mutate application state in the sink if observational behavior
is desired. Do not escape callbacks with longjmp. Synchronize instance access
and shared sink state externally; the busy flag is not a lock.

## Event contract

| Event | Index | Payload and ordering |
|---|---|---|
| TICK_BEGIN | NO_NODE | After busy guard acquired, before root visit |
| NODE_ENTER | Preorder node index | Before evaluating a node, even if evaluation returns an error |
| ACTION_ENTER | Action index | After setting active, before optional application enter callback |
| ACTION_EXIT | Action index | After clearing active and invoking optional application exit callback; reason valid |
| NODE_RESULT | Evaluated node index | After evaluation; error valid, status valid only on error NONE |
| SUBTREE_ABORT | Subtree root index | Before internal cancellation traversal, even if no active actions |
| INSTANCE_RESET | NO_NODE | Before full reset traversal (explicit abort, error recovery, destruction) |
| TICK_END | NO_NODE | After root result and any error recovery, before releasing busy guard |

`BREEZE_TRACE_NO_NODE` equals `SIZE_MAX`. Only NODE_RESULT and TICK_END
carry meaningful error/status fields; only ACTION_EXIT carries a meaningful
exit reason. Other fields are placeholders. No events are emitted for a
rejected tick or abort. Each actual node visit emits an enter/result pair,
including failures of the interpreter itself. Errors propagate up the stack;
reset events occur after the root's error result and before TICK_END.

A node result describes a past evaluation, not a guarantee of current
activation. In particular, a running child can be cancelled later during the
same tick. Cached Parallel children do not emit another node evaluation when
skipped. An aborted node is not evaluated again just to report cancellation;
use SUBTREE_ABORT and ACTION_EXIT to update an application-maintained view.
Full reset clears behavioral history; subtree abort preserves completed
cooldowns. Destruction emits reset and any outstanding aborted action exits,
without a synthetic root tick. Keep the sink alive until destroy returns, or
detach first if shutdown events are not needed.

## Verification

GCC and Clang Release and ASan/UBSan builds, tracing ON and OFF, each passed
all 22 CTest targets (176 target executions). The trace tests cover capability
handling, event order, optional action callbacks, timeout cancellation,
invalid-status recovery, independent sinks, detachment, explicit reset,
destruction and busy-guard rejection. ON and OFF builds also compiled the
existing benchmark targets.

With `-std=c17 -O3 -DNDEBUG` and strict warnings, the `.text` sections of
runtime.c, cancel.c and instance.c compiled without tracing were byte-identical
to BT9.3 under both tested compilers. This is a scoped object-code comparison,
not a linked executable or controlled performance benchmark. On tested x86-64,
instance headers are 32 bytes OFF and 48 bytes ON, node definitions remain
72 bytes in both. No extra execution-state bytes or library allocations are
introduced during ticking.

Controlled performance measurements, LTO and other platforms remain outside
this increment's verification. Measure enabled tracing with representative
sink implementations during BT9 acceptance.
