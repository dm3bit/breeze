// SPDX-License-Identifier: MIT
#include "unity.h"
#include "state.h"

#include <stdlib.h>

static breeze_tree_t* tree;
static breeze_builder_t* builder;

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
    TEST_ASSERT_TRUE(offset >= *end);
    TEST_ASSERT_TRUE(offset % alignment == 0);
    TEST_ASSERT_TRUE(offset <= tree->instance_memory_size);
    TEST_ASSERT_TRUE(size <= tree->instance_memory_size - offset);
    *end = offset + size;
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
    RUN_TEST(test_overflow);
    RUN_TEST(test_cumulative_overflow);
    RUN_TEST(test_null_accessor);
    return UNITY_END();
}
