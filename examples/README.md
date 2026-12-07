# Guard simulation

A deterministic public-API-only example. No graphics, ECS, threads, real-time clock,
Unity or ubench are required. Two guards share one tree and have separate contexts
and execution state. One simulation tick represents an application update, not a
fixed duration in seconds.

```sh
cmake -S . -B build/examples -DCMAKE_BUILD_TYPE=Debug \
  -DBREEZE_BUILD_TESTS=OFF -DBREEZE_BUILD_BENCHMARKS=OFF \
  -DBREEZE_BUILD_EXAMPLES=ON
cmake --build build/examples --parallel
./build/examples/examples/breeze_guard
```

```text
Reactive Selector
  Reactive Sequence
    Enemy visible?
    Parallel ALL
      Memory Sequence
        Retry(3): Find path
        Move (2 ticks)
        Repeat(2): Fire
      Track (5 ticks)
  Patrol (running)
```

Alpha sees an enemy on ticks 2–3 and loses sight on tick 4; its move and
tracking actions are cancelled. Bravo sees an enemy on ticks 3–7, retries
pathfinding, completes movement and two shots, and finishes tracking on tick 7.
Both return to patrol before shutdown. Pathfinding is simulated: each guard's
first attempt in the scenario fails, later attempts succeed. No actual pathfinding,
physics or rendering is implemented.

The example checks root statuses, cancellation, shot counts and balanced action
lifecycles even in Release builds, returning nonzero on failure. If both tests
and examples are enabled, CMake also registers `example_guard` with CTest.
The application owns contexts and static parameter objects; instances are
always destroyed before their shared tree. Action-local progress is initialized
in enter callbacks. The example models each action kind as having its own
resource slot so exiting patrol cannot accidentally cancel combat tracking.

## Contiguous populations

`breeze_dense_population` demonstrates dense caller-owned storage and sequential
block traversal without an instance-pointer table. Query
`breeze_instance_get_storage_stride()` once per shared tree, check multiplication
for overflow, initialize every live slot and destroy it before freeing storage.
`breeze_instance_pool` demonstrates dynamic slot reuse instead, using a free list
and occupancy table. Neither example requires a new population ownership API.

### Advanced selector NPC (`breeze_selector_npc`)

Demonstrates priority overrides (death/stun), reactive combat utility with a
switch threshold, weighted attack fallback, memory utility for idle goals, and
random idle activities. `selector_npc_model.h` shares the exact tree and
callbacks with the BT12.6 population benchmark. The example cycles scripted
perception inputs, prints active actions and checks balanced action lifetimes
on destruction. These inputs are synthetic; death is not permanent in this
fixture. The RNG and diagnostics belong to each NPC, not the shared tree.
See `docs/BT12_6_COMBINED_ACCEPTANCE.md` for the population runner.
