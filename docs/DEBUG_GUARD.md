# BT9.6 — Interactive guard debugger

`breeze_debug_guard` is an example application, not a new library API. It
uses the same guard model and 32-node topology as `breeze_advanced_guard`,
with optional names enabled. Two independent instances share the definition.
The 20 scripted simulation frames reproduce the advanced guard inputs; the
explicit abort at time 17.0 is deliberately left to the interactive user.

## Build and run

```sh
cmake -S . -B build/trace -DCMAKE_BUILD_TYPE=Debug \
    -DBREEZE_ENABLE_TRACE=ON -DBREEZE_BUILD_EXAMPLES=ON -DBREEZE_BUILD_TESTS=ON
cmake --build build/trace --parallel
./build/trace/examples/breeze_debug_guard
```

The example also works with `BREEZE_ENABLE_TRACE=OFF`: current-state
inspection and DOT export remain available, while historical results and
trace events are unavailable. No interactive terminal library is required.

| Command | Meaning |
| --- | --- |
| `step` | Advance both agents one scripted frame. |
| `run N` | Advance up to N remaining frames (1–20). |
| `select alpha` / `select beta` | Select the inspected agent, without advancing either. |
| `tree` | Print named topology, retained state and (if supported) history. |
| `state` | Print the standard Breeze text instance visualization. |
| `trace` | Print recent events for the selected agent, oldest first. |
| `abort` | Explicitly reset the selected instance, including cooldown history. |
| `export PATH` | Write the selected instance's retained state as DOT (overwrite PATH). |
| `help` / `quit` | Display commands / exit. |

The simulation does not use wall time, sleeps, threads or actual game systems.
Both agents advance together; `select` changes only the inspection target.
After the last frame, restart the executable to replay. `abort` does not
rewind time or reset application-side counters. Export accepts paths with
spaces without quoting; it does not interpret shell syntax.

Try this sequence:

```text
run 15
tree
export alpha.dot
select beta
tree
trace
select alpha
run 4
abort
step
tree
quit
```

At frame 15 (13.5 s), Alpha's special attack cooldown has an estimated 0.5 s
remaining; Alpha is running its normal attack recovery. Beta never chooses
the special attack. At frame 19 (17 s), Alpha completes another special
attack. Explicit abort allows it to activate again at frame 20 (17.5 s).

Optionally render the exported snapshot with `dot -Tsvg alpha.dot -o alpha.svg`.
Graphviz is not required to build, run or test the example. DOT export uses
the BT9.5 formatter and contains retained state, **not** the debugger's
application-managed historical statuses.

## History versus current state

Each agent owns a fixed 128-event ring and a 32-entry last-observation table.
An operation counter advances for each tick or explicit abort. The trace sink
copies events synchronously, including the operation number. When the ring
fills, its oldest event is overwritten and a counter records the loss. The
last-observation table remains available independently of ring eviction.
There is no allocation or mutable-state inspection in the sink; immutable
subtree boundaries are inspected to mark reset ranges.

- `last=... (this operation)` is the last actual evaluation result for that
  operation; `earlier` means a historical observation. `never evaluated`
  means the attached sink has not observed a result.
- `active` / `inactive` and `child=...` come from quiescent instance inspection.
  A historical RUNNING result can coexist with an inactive action.
- `reset range` indicates that a subtree interruption or instance reset
  covered the node in this operation. It does not prove the node was active
  or received an exit callback. `last exit=ABORTED` is a separate observation.
- Cooldown estimates use the known scripted simulation timestamp, not a
  fresh callback invocation. A retained record can have zero remaining time
  while awaiting reevaluation. Timeout elapsed time is last observed time.
- Reset preserves the debugger's historical observations. The interpreter
  clears execution progress and cooldown history; root status is displayed
  as not ticked since reset until the next successful tick.

This design keeps all event storage, history policy and presentation in the
application. The 32-node/128-event bounds are specific to this example,
not Breeze limits. The example uses only public headers and APIs.

## Verification

```sh
./build/trace/examples/breeze_debug_guard --self-test
ctest --test-dir build/trace -R 'example_debug_guard' --output-on-failure
```

The self-test checks independent agents, deterministic patrol timing,
independent historical observations, ring rollover and chronological order,
timeout abort, cooldown persistence, explicit reset and lifecycle balance.
The CLI regression test drives the real command parser, checks both tracing
modes, selection, export, malformed run counts and end-of-scenario behavior.
