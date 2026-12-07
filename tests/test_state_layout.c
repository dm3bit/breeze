// SPDX-License-Identifier: MIT
#include "unity.h"
#include "instance.h"

#include <stdlib.h>

static breeze_tree_t* tree;
static breeze_builder_t* builder;
static struct { size_t offset, size; } regions[32];
static size_t region_count;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

void setUp(void)
{
    tree = NULL;
    region_count = 0;
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
}

void tearDown(void)
{
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
}

static void check_region(size_t offset, size_t size, size_t alignment, size_t* end)
{
    TEST_ASSERT_TRUE(region_count < sizeof(regions) / sizeof(regions[0]));
    TEST_ASSERT_TRUE(offset % alignment == 0);
    TEST_ASSERT_TRUE(offset <= tree->instance_memory_size);
    TEST_ASSERT_TRUE(size <= tree->instance_memory_size - offset);
    for (size_t i = 0; i < region_count; ++i) {
        TEST_ASSERT_TRUE(offset + size <= regions[i].offset ||
            regions[i].offset + regions[i].size <= offset);
    }
    regions[region_count].offset = offset;
    regions[region_count++].size = size;
    if (offset + size > *end) *end = offset + size;
}

static void test_stateless_tree(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_TRUE(breeze_tree_get_instance_memory_size(tree) == 0);
    TEST_ASSERT_TRUE(tree->instance_memory_alignment == 1);
    TEST_ASSERT_TRUE(tree->nodes[0].state_offset == SIZE_MAX);
    TEST_ASSERT_TRUE(tree->nodes[1].state_offset == SIZE_MAX);
}

static void test_action_without_user_state(void)
{
    const breeze_action_desc_t desc = { .tick = tick };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    TEST_ASSERT_TRUE(tree->nodes[0].state_offset == 0);
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.user_state_offset == SIZE_MAX);
    TEST_ASSERT_TRUE(tree->instance_memory_size == sizeof(breeze_action_state_t));
}

static void test_mixed_layout(void)
{
    const breeze_action_desc_t aligned = {
        .tick = tick, .state_size = sizeof(max_align_t),
        .state_alignment = _Alignof(max_align_t),
    };
    const breeze_action_desc_t small = {
        .tick = tick, .state_size = 3, .state_alignment = 1,
    };
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &small));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &aligned));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    size_t end = 0;
    check_region(tree->nodes[0].state_offset, sizeof(breeze_composite_state_t),
                 _Alignof(breeze_composite_state_t), &end);
    check_region(tree->nodes[1].state_offset, sizeof(breeze_action_state_t),
                 _Alignof(breeze_action_state_t), &end);
    check_region(tree->nodes[1].data.action.user_state_offset, 3, 1, &end);
    check_region(tree->nodes[2].state_offset, sizeof(breeze_composite_state_t),
                 _Alignof(breeze_composite_state_t), &end);
    TEST_ASSERT_TRUE(tree->nodes[3].state_offset == SIZE_MAX);
    check_region(tree->nodes[4].state_offset, sizeof(breeze_action_state_t),
                 _Alignof(breeze_action_state_t), &end);
    check_region(tree->nodes[4].data.action.user_state_offset, sizeof(max_align_t),
                 _Alignof(max_align_t), &end);
    TEST_ASSERT_TRUE(end == breeze_tree_get_instance_memory_size(tree));
    TEST_ASSERT_TRUE(tree->instance_memory_alignment == _Alignof(max_align_t));
}

static void test_parallel_direct_children(void)
{
    const breeze_action_desc_t desc = { .tick = tick };
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_EQUAL_UINT32(3, tree->nodes[0].data.parallel.child_count);
    TEST_ASSERT_EQUAL_UINT32(2, tree->nodes[4].data.parallel.child_count);
    size_t end = 0;
    check_region(tree->nodes[0].state_offset, 3 * sizeof(breeze_parallel_child_state_t),
                 _Alignof(breeze_parallel_child_state_t), &end);
    check_region(tree->nodes[1].state_offset, sizeof(breeze_composite_state_t),
                 _Alignof(breeze_composite_state_t), &end);
    check_region(tree->nodes[3].state_offset, sizeof(breeze_action_state_t),
                 _Alignof(breeze_action_state_t), &end);
    check_region(tree->nodes[4].state_offset, 2 * sizeof(breeze_parallel_child_state_t),
                 _Alignof(breeze_parallel_child_state_t), &end);
    check_region(tree->nodes[5].state_offset, sizeof(breeze_action_state_t),
                 _Alignof(breeze_action_state_t), &end);
    check_region(tree->nodes[6].state_offset, sizeof(breeze_action_state_t),
                 _Alignof(breeze_action_state_t), &end);
    TEST_ASSERT_TRUE(end == tree->instance_memory_size);
}

static void test_compact_aligned_regions(void)
{
    const breeze_action_desc_t desc = {
        .tick = tick, .state_size = sizeof(max_align_t),
        .state_alignment = _Alignof(max_align_t),
    };
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    for (size_t i = 0; i < 8; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    }
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    size_t end = 0;
    check_region(tree->nodes[0].state_offset, 8, 1, &end);
    for (size_t i = 1; i <= 8; ++i) {
        check_region(tree->nodes[i].state_offset, sizeof(breeze_action_state_t),
                     _Alignof(breeze_action_state_t), &end);
        check_region(tree->nodes[i].data.action.user_state_offset, desc.state_size,
                     desc.state_alignment, &end);
    }
    TEST_ASSERT_TRUE(end == 8 * (desc.state_size + sizeof(breeze_action_state_t) + 1));
    TEST_ASSERT_TRUE(end == tree->instance_memory_size);
    TEST_ASSERT_EQUAL_UINT(1, sizeof(breeze_parallel_child_state_t));
}

static void test_packing_fallback(void)
{
    /* An odd-sized aligned user region can make alignment sorting worse.
     * On the usual 32-bit cursor / 8-byte alignment layout, preorder is
     * 9 bytes versus 11 bytes packed. Compute the reference portably. */
    const size_t a = _Alignof(double);
    const breeze_action_desc_t small = {.tick = tick, .state_size = 1, .state_alignment = 1};
    const breeze_action_desc_t aligned = {.tick = tick, .state_size = 1, .state_alignment = a};
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &small));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &aligned));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    size_t preorder = sizeof(breeze_composite_state_t);
    const size_t action_alignment = _Alignof(breeze_action_state_t);
    preorder = (preorder + action_alignment - 1) / action_alignment * action_alignment;
    preorder += sizeof(breeze_action_state_t) + 1;
    preorder = (preorder + action_alignment - 1) / action_alignment * action_alignment;
    preorder += sizeof(breeze_action_state_t);
    preorder = (preorder + a - 1) / a * a + 1;
    TEST_ASSERT_TRUE(tree->instance_memory_size <= preorder);
    size_t end = 0;
    check_region(tree->nodes[0].state_offset, sizeof(breeze_composite_state_t),
                 _Alignof(breeze_composite_state_t), &end);
    for (size_t i = 1; i <= 2; ++i) {
        check_region(tree->nodes[i].state_offset, sizeof(breeze_action_state_t), action_alignment, &end);
        check_region(tree->nodes[i].data.action.user_state_offset, 1, i == 1 ? 1 : a, &end);
    }
    TEST_ASSERT_TRUE(end == tree->instance_memory_size);
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static void test_wide_running_child(void)
{
    const breeze_action_desc_t desc = {.tick = running};
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < 300; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    }
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    const breeze_composite_state_t* state = breeze_instance_state(instance, tree->nodes[0].state_offset);
    TEST_ASSERT_EQUAL_UINT32(301, state->running_child);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(BREEZE_INVALID_NODE_INDEX, state->running_child);
    breeze_instance_destroy(instance);
}

static void test_prepared_composite_metadata(void)
{
    /* Both policies and both composite types, including an appended tree. */
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_EQUAL_INT(BREEZE_FAILURE, tree->nodes[0].data.composite.continue_status);
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, tree->nodes[1].data.composite.continue_status);

    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, tree));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_t* composed = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(composed);
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, composed->nodes[0].data.composite.continue_status);
    TEST_ASSERT_EQUAL_INT(BREEZE_FAILURE, composed->nodes[1].data.composite.continue_status);
    TEST_ASSERT_EQUAL_INT(BREEZE_FAILURE, composed->nodes[2].data.composite.continue_status);
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, composed->nodes[3].data.composite.continue_status);
    breeze_instance_t* instance = breeze_instance_create(composed, NULL);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    breeze_instance_destroy(instance);
    breeze_tree_destroy(composed);
}

static void test_overflow(void)
{
    const breeze_action_desc_t desc = {
        .tick = tick, .state_size = SIZE_MAX, .state_alignment = 1,
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OVERFLOW, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    build();
}

static void test_cumulative_overflow(void)
{
    const breeze_action_desc_t desc = {
        .tick = tick, .state_size = SIZE_MAX / 2, .state_alignment = 1,
    };
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OVERFLOW, breeze_builder_get_error(builder));
}

static void test_null_accessor(void)
{
    TEST_ASSERT_TRUE(breeze_tree_get_instance_memory_size(NULL) == 0);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_stateless_tree);
    RUN_TEST(test_action_without_user_state);
    RUN_TEST(test_mixed_layout);
    RUN_TEST(test_parallel_direct_children);
    RUN_TEST(test_compact_aligned_regions);
    RUN_TEST(test_packing_fallback);
    RUN_TEST(test_wide_running_child);
    RUN_TEST(test_prepared_composite_metadata);
    RUN_TEST(test_overflow);
    RUN_TEST(test_cumulative_overflow);
    RUN_TEST(test_null_accessor);
    return UNITY_END();
}
