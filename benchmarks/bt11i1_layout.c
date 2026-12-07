// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"

static void print_layout(const char* name, breeze_tree_t* tree)
{
    if (!tree) abort();
    const size_t bytes = breeze_instance_get_storage_size(tree);
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    printf("%s,%zu,%zu,%zu,%zu\n", name,
        breeze_tree_get_instance_memory_size(tree), bytes, alignment,
        (bytes + alignment - 1) / alignment * alignment);
    breeze_tree_destroy(tree);
}

static breeze_status_t immediate(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

int main(void)
{
    printf("shape,state_bytes,storage_bytes,alignment,stride\n");
    print_layout("guard", create_tree(false));
    breeze_builder_t* b = breeze_builder_create();
    if (!b) abort();
    if (!breeze_builder_condition(b, critical, NULL)) abort();
    print_layout("condition", breeze_builder_build(b));
    breeze_builder_reset(b);
    if (!breeze_builder_wait_time(b, &(breeze_std_wait_time_t){.duration = 1, .clock = clock_seconds})) abort();
    print_layout("wait", breeze_builder_build(b));
    breeze_builder_reset(b);
    const breeze_action_desc_t desc = {.tick = immediate, .state_size = sizeof(max_align_t),
        .state_alignment = _Alignof(max_align_t)};
    if (!breeze_builder_parallel(b, BREEZE_PARALLEL_ALL)) abort();
    for (size_t i = 0; i < 8; ++i) if (!breeze_builder_action(b, &desc)) abort();
    if (!breeze_builder_end(b)) abort();
    print_layout("aligned_parallel_8", breeze_builder_build(b));
    breeze_builder_destroy(b);
    return 0;
}
