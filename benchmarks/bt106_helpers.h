// SPDX-License-Identifier: MIT
#ifndef BT106_HELPERS_H
#define BT106_HELPERS_H
#include "bt106_guard_model.h"
#include "tree.h"
#include "instance.h"

static inline void require(bool ok) { if (!ok) abort(); }
static inline breeze_tree_t* finish(breeze_builder_t* b)
{
    breeze_tree_t* tree = breeze_builder_build(b);
    require(tree != NULL);
    breeze_builder_destroy(b);
    return tree;
}
static inline void print_layout(const char* label, const breeze_tree_t* t)
{
    const size_t a = t->instance_memory_alignment;
    const size_t padding = (a - sizeof(breeze_instance_t) % a) % a;
    const size_t metadata = t->metadata ? t->metadata->size : 0;
    const size_t shared = sizeof(*t) + t->node_count * sizeof(breeze_node_t) +
        t->owned_parameters_size + metadata +
        (t->stateful_nodes ? t->stateful_node_count * sizeof(breeze_node_index_t) : 0);
    printf("definition,%s,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", label,
        t->node_count, t->instance_memory_size, a, sizeof(breeze_instance_t),
        sizeof(breeze_instance_t) + padding + t->instance_memory_size,
        shared, t->owned_parameters_size, metadata, t->stateful_node_count);
}
typedef void (*branch_fn)(breeze_builder_t*, bool);
static const branch_fn branches[] = {build_retreat, build_combat, build_search, build_patrol, build_idle};
static inline void create_library(breeze_tree_t* parts[5])
{
    breeze_builder_t* b = breeze_builder_create();
    require(b != NULL);
    for (size_t i = 0; i < 5; ++i) {
        branches[i](b, true);
        parts[i] = breeze_builder_build(b);
        require(parts[i] != NULL);
        breeze_builder_reset(b);
    }
    breeze_builder_destroy(b);
}
static inline void destroy_library(breeze_tree_t* parts[5])
{
    for (size_t i = 0; i < 5; ++i) breeze_tree_destroy(parts[i]);
}
static inline breeze_tree_t* make_archetype(breeze_tree_t* const parts[5], unsigned mask, bool composed)
{
    breeze_builder_t* b = breeze_builder_create();
    require(b != NULL);
    require(breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE));
    require(breeze_builder_set_node_name(b, mask == 31u ? "GuardAI" : mask == 18u ? "Berserker" : "Scout"));
    for (size_t i = 0; i < 5; ++i) if (mask & (1u << i)) {
#ifdef BT106_COMPOSITION
        if (composed) require(breeze_builder_append_tree(b, parts[i]));
        else
#else
        (void)parts;
        require(!composed);
#endif
        branches[i](b, true);
    }
    require(breeze_builder_end(b));
    return finish(b);
}
#endif
