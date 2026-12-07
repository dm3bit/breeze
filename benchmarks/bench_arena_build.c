// SPDX-License-Identifier: MIT
#include "bt106_helpers.h"
#include "ubench.h"
#define main arena_example_main
#include "../examples/arena.c"
#undef main
static arena_t temp, persistent;
static const bool value = true;
static bool predicate(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}
static void construct(bool arena)
{
    breeze_builder_t* b;
    breeze_allocator_t a = arena_allocator(&temp), p = arena_allocator(&persistent);
    b = arena ? breeze_builder_create_with_allocator(&a) : breeze_builder_create();
    require(b != NULL);
    require(breeze_builder_sequence(b, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < 128; ++i) {
        require(breeze_builder_condition_copy(b, predicate, &value, sizeof(value)));
        require(breeze_builder_set_node_name(b, "Enabled"));
        require(breeze_builder_set_node_id(b, i+1));
    }
    require(breeze_builder_end(b));
    breeze_tree_t* t = arena ? breeze_builder_build_with_allocator(b, &p) : breeze_builder_build(b);
    require(t != NULL && breeze_tree_get_node_count(t) == 129);
    breeze_builder_destroy(b);
    breeze_tree_destroy(t);
    if (arena) {
        require(!temp.live && !temp.bytes && !persistent.live && !persistent.bytes);
        /* Reset without the example's debug poisoning; backing allocations are reused. */
        temp.used = persistent.used = 0;
    }
}
UBENCH(arena,heap) { for (size_t i=0;i<32;++i) construct(false); }
UBENCH(arena,bump) { for (size_t i=0;i<32;++i) construct(true); }
UBENCH_STATE();
int main(int argc, const char* const argv[])
{
    temp.capacity = persistent.capacity = 262144;
    temp.memory = malloc(temp.capacity); persistent.memory = malloc(persistent.capacity);
    require(temp.memory && persistent.memory);
    int rc = ubench_main(argc,argv);
    printf("arena_peak,%zu,%zu\n", temp.peak,persistent.peak);
    free(temp.memory); free(persistent.memory);
    return rc;
}
