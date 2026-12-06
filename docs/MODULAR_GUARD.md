# Modular guard example (BT10.5)

`breeze_modular_guard` demonstrates build-time reuse of five independently
finalized, named behavior definitions. `advanced_guard_model.h` supplies the
existing example's callbacks and five branch-building functions; the direct
advanced guard example still appends those same branches directly to one builder.
The modular example uses only public Breeze APIs.

| Archetype | Priority order | Nodes | State bytes (tested x86-64) |
| --- | --- | ---: | ---: |
| Guard | Retreat, Combat, Search, Patrol, Idle | 32 | 226 |
| Berserker | Combat, Idle | 14 | 89 |
| Scout | Retreat, Search, Patrol, Idle | 20 | 138 |

The root of each archetype is a reactive selector. `create_behaviors()` builds
one source definition per behavior, resetting the builder between builds.
`create_archetype()` appends the selected definitions to a fresh builder.
Intermediate source trees are destroyed before instance creation. Owned action
parameters, standard behavior configurations and names therefore must remain
valid in the destination definitions independently of the sources. Borrowed
pointers and nested pointers still obey the ordinary shallow-copy lifetime
contract. No runtime subtree references are introduced.

## Build and run

```sh
cmake -S . -B build/debug -DCMAKE_BUILD_TYPE=Debug \
    -DBREEZE_BUILD_EXAMPLES=ON -DBREEZE_BUILD_TESTS=ON
cmake --build build/debug --parallel
./build/debug/examples/breeze_modular_guard
ctest --test-dir build/debug -R example_modular_guard --output-on-failure
```

Both tracing modes work; tracing is not needed to run the simulation or export
snapshots. Each of the eight frames supplies identical external inputs and
scripted random samples to three independent application contexts. Remembered
locations are acquired by an input at frame 4, then may be cleared by search.
The scenario checks the following in Release as well as Debug:

- At time 0, Guard and Scout attempt patrol while Berserker idles.
- At times 1 and 2, Guard and Berserker start and complete special attacks;
  Scout continues its own non-combat behavior.
- At time 3, Guard and Scout retreat; Berserker uses a normal attack while its
  special attack is cooling down.
- At time 4, Guard and Scout cancel retreat and search; Berserker idles.
- At time 6, Guard and Scout complete their search and clear remembered locations.
- At time 7, Guard and Berserker activate another special attack; Scout patrols.
- The example prints retained state, resets all instances and checks balanced
  action lifecycles. Errors go to stderr and cause a nonzero exit code.

The simulation is synthetic, finite and deterministic. It demonstrates tree
composition rather than actual combat, navigation or a game loop. No tracing
sink is installed. The model assumes at most one active occurrence of each
application action kind per agent; it is not intended for arbitrary parallel
copies of that model.

## Export

The case-sensitive archetype names are `Guard`, `Berserker`, and `Scout`.
`--dot` exports an immutable definition without ticking. `--state-dot` runs the
same checked scenario and exports retained instance state at time 7. Both modes
write only DOT to stdout; Graphviz is an optional external tool.

```sh
./build/debug/examples/breeze_modular_guard --dot Guard > guard.dot
./build/debug/examples/breeze_modular_guard --state-dot Scout > scout-state.dot
dot -Tsvg guard.dot -o guard.svg
dot -Tsvg scout-state.dot -o scout-state.svg
```

The state export does not contain historical evaluation results, only the
existing visualization API's snapshot. Application IDs are not automatically
assigned; node names are preserved and indices are local to each archetype.

## Tests

`example_modular_guard` runs the checked eight-frame scenario. The separate
`example_modular_guard_dot` CTest runs both export modes for each archetype,
checks DOT-only output and rejects an unknown archetype. Neither test depends
on Graphviz. Existing direct-versus-composed differential tests remain in place.
