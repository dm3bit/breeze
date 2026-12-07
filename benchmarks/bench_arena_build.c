// SPDX-License-Identifier: MIT
#include "bt106_helpers.h"
#include "ubench.h"
#ifdef BT116_ALLOCATOR
#define main arena_example_main
#include "../examples/arena.c"
#undef main
static arena_t temp, persistent;
#endif
static const bool value = true;
static bool predicate(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}
static void construct(bool arena)
{
    breeze_builder_t* b;
#ifdef BT116_ALLOCATOR
    breeze_allocator_t a = arena_allocator(&temp), p = arena_allocator(&persistent);
    b = arena ? breeze_builder_create_with_allocator(&a) : breeze_builder_create();
#else
    require(!arena);
    b = breeze_builder_create();
#endif
    require(b != NULL);
    require(breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < 128; ++i) {
        require(breeze_builder_condition_copy(b, predicate, &value, sizeof(value)));
        require(breeze_builder_set_node_name(b, "Enabled"));
        require(breeze_builder_set_node_id(b, i+1));
    }
    require(breeze_builder_end(b));
#ifdef BT116_ALLOCATOR
    breeze_tree_t* t = arena ? breeze_builder_build_with_allocator(b, &p) : breeze_builder_build(b);
#else
    breeze_tree_t* t = breeze_builder_build(b);
#endif
    require(t != NULL && breeze_tree_get_node_count(t) == 129);
    breeze_builder_destroy(b);
    breeze_tree_destroy(t);
#ifdef BT116_ALLOCATOR
    if (arena) {
        require(!temp.live && !temp.bytes && !persistent.live && !persistent.bytes);
        /* Reset without the example's debug poisoning; backing allocations are reused. */
        temp.used = persistent.used = 0;
    }
#endif
}
UBENCH(arena,heap) { for (size_t i=0;i<32;++i) construct(false); }
#ifdef BT116_ALLOCATOR
UBENCH(arena,bump) { for (size_t i=0;i<32;++i) construct(true); }
#endif
UBENCH_STATE();
int main(int argc, const char* const argv[])
{
#ifdef BT116_ALLOCATOR
    temp.capacity = persistent.capacity = 262144;
    temp.memory = malloc(temp.capacity); persistent.memory = malloc(persistent.capacity);
    require(temp.memory && persistent.memory);
#endif
    int rc = ubench_main(argc,argv);
#ifdef BT116_ALLOCATOR
    printf("arena_peak,%zu,%zu\n", temp.peak,persistent.peak);
    free(temp.memory); free(persistent.memory);
#endif
    return rc;
}
