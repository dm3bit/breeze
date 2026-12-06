// SPDX-License-Identifier: MIT
#include "unity.h"
#include "breeze.h"
#include "breeze_inspect.h"

static breeze_builder_t* builder;
static breeze_tree_t* source;
static breeze_tree_t* destination;
static breeze_instance_t* instance;
static int parameter = 7;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    return *(const int*)parameters == 7;
}

static void enter(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(int*)state = 0;
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    return ++*(int*)state == 2 ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    source = NULL;
    destination = NULL;
    instance = NULL;
}

void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(destination);
    breeze_tree_destroy(source);
    breeze_builder_destroy(builder);
}

static void make_source(void)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick,
        .state_size = sizeof(int), .state_alignment = _Alignof(int),
    };
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &parameter));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    source = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_reset(builder);
}

static void build_destination(void)
{
    destination = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(destination);
    breeze_tree_destroy(source);
    source = NULL;
    instance = breeze_instance_create(destination, NULL);
    TEST_ASSERT_NOT_NULL(instance);
}

static void expect_tick(breeze_status_t expected)
{
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void test_repeated_subtree(void)
{
    make_source();
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_destroy(source);
    source = NULL;
    build_destination();
    TEST_ASSERT_EQUAL_UINT(7, breeze_tree_get_node_count(destination));
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(destination, 1, &info));
    TEST_ASSERT_EQUAL_UINT(4, info.subtree_end);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(destination, 4, &info));
    TEST_ASSERT_EQUAL_UINT(7, info.subtree_end);
    expect_tick(BREEZE_RUNNING);
    breeze_node_state_info_t state;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_node(instance, 1, &state));
    TEST_ASSERT_EQUAL_UINT(3, state.state.running_child);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_node(instance, 4, &state));
    TEST_ASSERT_EQUAL_UINT(6, state.state.running_child);
    expect_tick(BREEZE_SUCCESS);
    expect_tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    expect_tick(BREEZE_RUNNING);
}

static void test_root_and_decorator(void)
{
    make_source();
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    destination = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(destination);
    TEST_ASSERT_EQUAL_UINT(breeze_tree_get_instance_memory_size(source),
        breeze_tree_get_instance_memory_size(destination));
    breeze_tree_destroy(destination);
    destination = NULL;
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 1));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build_destination();
    expect_tick(BREEZE_FAILURE);
}

static void test_rejections_and_reset(void)
{
    make_source();
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    for (size_t i = 0; i < 127; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    }
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_DEPTH_LIMIT, breeze_builder_get_error(builder));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    build_destination();
    expect_tick(BREEZE_RUNNING);
}

static void test_unsupported_ownership(void)
{
    TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &parameter, sizeof(parameter)));
    source = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_UNSUPPORTED_FEATURE, breeze_builder_get_error(builder));
    breeze_tree_destroy(source);
    source = NULL;
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &parameter));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "named"));
    source = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_UNSUPPORTED_FEATURE, breeze_builder_get_error(builder));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_repeated_subtree);
    RUN_TEST(test_root_and_decorator);
    RUN_TEST(test_rejections_and_reset);
    RUN_TEST(test_unsupported_ownership);
    return UNITY_END();
}
