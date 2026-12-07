# Owned node parameters (BT8.2)

The ordinary `breeze_builder_action()`, `breeze_builder_condition()` and
`breeze_builder_set_child_utility()` APIs borrow their parameter pointers. Use the corresponding `_copy` APIs
when the definition needs to own a snapshot of the supplied object:

```c
typedef struct {
    float threshold;
} health_parameters_t;

static bool low_health(void* context, const void* parameters)
{
    const float* health = context;
    const health_parameters_t* config = parameters;
    return *health < config->threshold;
}

/* A compound literal is safe: it is copied during this call. */
bool ok = breeze_builder_condition_copy(
    builder,
    low_health,
    &(health_parameters_t){.threshold = 25.0f},
    sizeof(health_parameters_t)
);
```

An action uses the same mechanism:

```c
const health_parameters_t config = {.threshold = 25.0f};
const breeze_action_desc_t desc = {
    .tick = my_action,
    .parameters = &config,
};

bool ok = breeze_builder_action_copy(builder, &desc, sizeof(config));
```

For utility selectors, `breeze_builder_set_child_utility_copy(builder, ordinal,
callback, parameters, size)` copies the parameter object for a completed direct
child of the open selector. It follows the same lifetime and alignment rules.

The configuration object must be readable for its complete size during append.
Null pointers and zero sizes are rejected. The APIs support objects with
fundamental alignment requirements (up to `_Alignof(max_align_t)`). They do not
support over-aligned objects. Pass the complete object size, normally `sizeof`
the configuration type. Callbacks must treat the resulting parameter object as
immutable. Nested pointers, including pointers into the original object, are
copied as pointer values, not followed or relocated. Their targets remain
borrowed and must stay valid whenever accessed. This is not serialization,
recursive cloning, or a resource-ownership transfer.

## Lifetimes

1. The builder makes a copy immediately on a successful append.
2. Each successful `breeze_builder_build()` creates an independent packed,
   aligned parameter block belonging to that tree and redirects the relevant
   node parameter pointers to the block. Utility callback parameters instead
   receive independently owned copies associated with their table entries.
3. Resetting or destroying the builder releases its temporary copies without
   affecting finalized trees.
4. Destroying a tree releases its owned parameter storage. Instances must be
   destroyed before the tree they reference.

Multiple instances of the same tree share its immutable parameters. Mutable
per-agent execution data belongs in the instance context or action state.

All five helpers in `breeze_std.h` now copy their outer configuration structs
at append time. Provider parameter objects referenced by fields within those
structs are still borrowed. No provider signatures or execution semantics
have changed.

```c
breeze_builder_wait_time(builder, &(breeze_std_wait_time_t){
    .duration = 2.5,
    .clock = simulation_time,
});
```

## Storage and errors

Owned parameters add one pointer and one size field to the private tree
header. Trees containing only borrowed parameters allocate no parameter block.
The builder temporarily allocates a metadata entry and a copy for each owned
parameter. Action and condition parameter bytes use a packed block with fundamental
alignment and checked aggregate size arithmetic. Utility parameters use owned
entries in the optional utility table. All additional
allocations occur during construction, never during a tick or cancellation.

Allocation failures set the sticky `BREEZE_ERROR_OUT_OF_MEMORY`; aggregate
size overflow sets `BREEZE_ERROR_OVERFLOW`. A failed build returns NULL and
frees the incomplete tree. Reset or destroy releases all retained builder
copies. Previously finalized trees remain independent.

Linux GCC/Clang non-LTO builds also register a test-only allocator-failure
suite using GNU-compatible linker wrapping. It covers three append allocation
failure points and four finalization allocation failure points. This mechanism
is not linked into the production library. Other configurations still run the
portable ownership tests.
