// SPDX-License-Identifier: MIT
#include "bt106_helpers.h"
#include "ubench.h"
#define BATCH 32u
#define WIDTH 16u
#define COPIES 8u
static breeze_tree_t* sources[3];
static breeze_tree_t* library[5];
static const unsigned value = 7u;
static bool accept(void* context, const void* parameters)
{
    (void)context;
    return *(const unsigned*)parameters == value;
}
static void branch(breeze_builder_t* b, unsigned kind)
{
    require(breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < WIDTH; ++i) {
        if (kind == 1u) require(breeze_builder_condition_copy(b, accept, &value, sizeof(value)));
        else require(breeze_builder_condition(b, accept, &value));
        if (kind == 2u) {
            require(breeze_builder_set_node_name(b, "Reusable condition"));
            require(breeze_builder_set_node_id(b, i + 1u));
        }
    }
    require(breeze_builder_end(b));
}
static breeze_tree_t* source(unsigned kind)
{
    breeze_builder_t* b = breeze_builder_create(); require(b != NULL);
    branch(b, kind); return finish(b);
}
static breeze_tree_t* destination(unsigned kind, bool composed, size_t copies)
{
    breeze_builder_t* b = breeze_builder_create(); require(b != NULL);
    require(breeze_builder_parallel(b, BREEZE_PARALLEL_ALL));
    for (size_t i = 0; i < copies; ++i) {
#ifdef BT106_COMPOSITION
        if (composed) require(breeze_builder_append_tree(b, sources[kind]));
        else
#else
        require(!composed);
#endif
        branch(b, kind);
    }
    require(breeze_builder_end(b)); return finish(b);
}
static void measure(unsigned kind, bool composed, size_t copies)
{
    for (size_t i = 0; i < BATCH; ++i) breeze_tree_destroy(destination(kind, composed, copies));
}
static void measure_source(unsigned kind)
{
    for (size_t i = 0; i < BATCH; ++i) breeze_tree_destroy(source(kind));
}
UBENCH(compose, source_borrowed) { measure_source(0u); }
UBENCH(compose, source_owned) { measure_source(1u); }
UBENCH(compose, source_named) { measure_source(2u); }
UBENCH(compose, direct_borrowed) { measure(0u, false, COPIES); }
UBENCH(compose, direct_owned) { measure(1u, false, COPIES); }
UBENCH(compose, direct_named) { measure(2u, false, COPIES); }
#ifdef BT106_COMPOSITION
UBENCH(compose, append_borrowed) { measure(0u, true, COPIES); }
UBENCH(compose, append_owned) { measure(1u, true, COPIES); }
UBENCH(compose, append_named) { measure(2u, true, COPIES); }
UBENCH(compose, append_owned_1) { measure(1u, true, 1u); }
UBENCH(compose, append_owned_64) { measure(1u, true, 64u); }
#endif
static void archetype_set(bool composed, breeze_tree_t* const parts[5])
{
    const unsigned masks[] = {31u, 18u, 29u};
    for (size_t i = 0; i < 3; ++i) breeze_tree_destroy(make_archetype(parts, masks[i], composed));
}
UBENCH(compose, library) {
    for (size_t i = 0; i < BATCH; ++i) { breeze_tree_t* parts[5]; create_library(parts); destroy_library(parts); }
}
UBENCH(compose, archetypes_direct) {
    for (size_t i = 0; i < BATCH; ++i) archetype_set(false, NULL);
}
#ifdef BT106_COMPOSITION
UBENCH(compose, archetypes_reuse) {
    for (size_t i = 0; i < BATCH; ++i) archetype_set(true, library);
}
UBENCH(compose, archetypes_full) {
    for (size_t i = 0; i < BATCH; ++i) { breeze_tree_t* parts[5]; create_library(parts); archetype_set(true, parts); destroy_library(parts); }
}
#endif
UBENCH_STATE();
int main(int argc, const char* const argv[])
{
    const char* labels[] = {"borrowed", "owned", "named"};
    for (unsigned k = 0; k < 3u; ++k) {
        sources[k] = source(k);
        breeze_tree_t* direct = destination(k, false, COPIES);
        require(direct->node_count == 1u + COPIES * (WIDTH + 1u));
        print_layout(labels[k], direct);
#ifdef BT106_COMPOSITION
        breeze_tree_t* composed = destination(k, true, COPIES);
        require(composed->node_count == direct->node_count &&
            composed->instance_memory_size == direct->instance_memory_size &&
            composed->instance_memory_alignment == direct->instance_memory_alignment &&
            composed->owned_parameters_size == direct->owned_parameters_size &&
            composed->stateful_node_count == direct->stateful_node_count &&
            (composed->stateful_nodes != NULL) == (direct->stateful_nodes != NULL) &&
            (composed->metadata ? composed->metadata->size : 0) ==
                (direct->metadata ? direct->metadata->size : 0));
        breeze_instance_t* inst = breeze_instance_create(composed, NULL);
        breeze_status_t status;
        require(inst != NULL && !breeze_tick(inst, &status) && status == BREEZE_SUCCESS);
        breeze_instance_destroy(inst);
        breeze_tree_destroy(composed);
#endif
        breeze_tree_destroy(direct);
    }
    create_library(library);
    int rc = ubench_main(argc, argv);
    destroy_library(library);
    for (unsigned k = 0; k < 3u; ++k) breeze_tree_destroy(sources[k]);
    return rc;
}
