// SPDX-License-Identifier: MIT
#include "unity.h"
#include "tree.h"

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_tree_t* second;
static const int parameter = 42;

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static const breeze_action_desc_t desc = { .tick = action };

void setUp(void)
{
    tree = NULL;
    second = NULL;
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
}

void tearDown(void)
{
    breeze_tree_destroy(tree);
    breeze_tree_destroy(second);
    breeze_builder_destroy(builder);
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_builder_get_error(builder));
}

static void expect_error(breeze_error_t error)
{
    TEST_ASSERT_EQUAL_INT(error, breeze_builder_get_error(builder));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    TEST_ASSERT_EQUAL_INT(error, breeze_builder_get_error(builder));
}

static void test_single_action(void)
{
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    TEST_ASSERT_EQUAL_UINT32(1, tree->nodes[0].subtree_end);
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.desc.tick == action);
}

static void test_nested_preorder(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &parameter));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    const uint32_t ends[] = {8, 4, 3, 4, 8, 7, 7, 8};
    const breeze_node_type_t types[] = {
        BREEZE_NODE_SELECTOR, BREEZE_NODE_SEQUENCE, BREEZE_NODE_CONDITION,
        BREEZE_NODE_ACTION, BREEZE_NODE_PARALLEL, BREEZE_NODE_INVERTER,
        BREEZE_NODE_CONDITION, BREEZE_NODE_ACTION,
    };
    TEST_ASSERT_TRUE(tree->node_count == 8);
    for (size_t i = 0; i < 8; ++i) {
        TEST_ASSERT_EQUAL_UINT32(ends[i], tree->nodes[i].subtree_end);
        TEST_ASSERT_EQUAL_INT(types[i], tree->nodes[i].type);
        const bool stateless = types[i] == BREEZE_NODE_CONDITION ||
                               types[i] == BREEZE_NODE_INVERTER;
        TEST_ASSERT_TRUE((tree->nodes[i].state_offset ==
                          BREEZE_INVALID_STATE_OFFSET) == stateless);
    }
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_MEMORY, tree->nodes[1].data.composite.policy);
    TEST_ASSERT_EQUAL_INT(BREEZE_PARALLEL_ANY, tree->nodes[4].data.parallel.policy);
    TEST_ASSERT_TRUE(tree->nodes[2].data.condition.parameters == &parameter);
}

static void test_descriptor_copy(void)
{
    breeze_action_desc_t local = desc;
    local.parameters = &parameter;
    local.state_size = sizeof(int);
    local.state_alignment = _Alignof(int);
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &local));
    local = (breeze_action_desc_t) {0};
    build();
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.desc.tick == action);
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.desc.parameters == &parameter);
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.desc.state_size == sizeof(int));
    TEST_ASSERT_TRUE(tree->nodes[0].data.action.desc.state_alignment == _Alignof(int));
}

static void test_build_ownership(void)
{
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    second = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(second);
    TEST_ASSERT_TRUE(tree != second && tree->nodes != second->nodes);
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    breeze_builder_destroy(builder);
    builder = NULL;
    TEST_ASSERT_EQUAL_INT(BREEZE_NODE_ACTION, tree->nodes[0].type);
    TEST_ASSERT_EQUAL_INT(BREEZE_NODE_ACTION, second->nodes[0].type);
}

static void test_growth(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < 1024; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    }
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_TRUE(tree->node_count == 1025);
    TEST_ASSERT_EQUAL_UINT32(1025, tree->nodes[0].subtree_end);
    for (uint32_t i = 1; i < 1025; ++i) {
        TEST_ASSERT_EQUAL_UINT32(i + 1u, tree->nodes[i].subtree_end);
    }
}

static void test_empty_build(void)
{
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_unclosed_build(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_extra_root(void)
{
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &desc));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_extra_end(void)
{
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_empty_composite(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_empty_inverter(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_inverter_extra_child(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_FALSE(breeze_builder_inverter(builder));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
}

static void test_invalid_action(void)
{
    const breeze_action_desc_t invalid = {0};
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &invalid));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
}

static void test_null_descriptor(void)
{
    TEST_ASSERT_FALSE(breeze_builder_action(builder, NULL));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
}

static void test_invalid_condition(void)
{
    TEST_ASSERT_FALSE(breeze_builder_condition(builder, NULL, NULL));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
}

static void test_invalid_alignment(void)
{
    breeze_action_desc_t invalid = desc;
    invalid.state_size = 8;
    invalid.state_alignment = 3;
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &invalid));
    expect_error(BREEZE_ERROR_UNSUPPORTED_ALIGNMENT);
}

static void test_invalid_policy(void)
{
    TEST_ASSERT_FALSE(breeze_builder_sequence(builder, (breeze_composite_policy_t)255));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_selector(builder, (breeze_composite_policy_t)255));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_parallel(builder, (breeze_parallel_policy_t)255));
    expect_error(BREEZE_ERROR_INVALID_ARGUMENT);
}

static void test_sticky_error_and_reset(void)
{
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_FALSE(breeze_builder_action(builder, NULL));
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_FALSE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    expect_error(BREEZE_ERROR_INVALID_STRUCTURE);
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    build();
    TEST_ASSERT_TRUE(tree->node_count == 1);
}

static void test_reset_open_tree(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    build();
    TEST_ASSERT_TRUE(tree->node_count == 1);
}

static void test_depth_boundary(void)
{
    for (size_t i = 1; i < BREEZE_MAX_TREE_DEPTH; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    }
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    for (size_t i = 1; i < BREEZE_MAX_TREE_DEPTH; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_end(builder));
    }
    build();
    TEST_ASSERT_TRUE(tree->node_count == BREEZE_MAX_TREE_DEPTH);
}

static void test_depth_exceeded(void)
{
    for (size_t i = 0; i < BREEZE_MAX_TREE_DEPTH; ++i) {
        TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    }
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &desc));
    expect_error(BREEZE_ERROR_DEPTH_LIMIT);
}

static void test_null_builder(void)
{
    TEST_ASSERT_FALSE(breeze_builder_action(NULL, &desc));
    TEST_ASSERT_FALSE(breeze_builder_condition(NULL, condition, NULL));
    TEST_ASSERT_FALSE(breeze_builder_sequence(NULL, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_FALSE(breeze_builder_selector(NULL, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_FALSE(breeze_builder_parallel(NULL, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_FALSE(breeze_builder_inverter(NULL));
    TEST_ASSERT_FALSE(breeze_builder_end(NULL));
    TEST_ASSERT_NULL(breeze_builder_build(NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(NULL));
    breeze_builder_reset(NULL);
    breeze_builder_destroy(NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_single_action);
    RUN_TEST(test_nested_preorder);
    RUN_TEST(test_descriptor_copy);
    RUN_TEST(test_build_ownership);
    RUN_TEST(test_growth);
    RUN_TEST(test_empty_build);
    RUN_TEST(test_unclosed_build);
    RUN_TEST(test_extra_root);
    RUN_TEST(test_extra_end);
    RUN_TEST(test_empty_composite);
    RUN_TEST(test_empty_inverter);
    RUN_TEST(test_inverter_extra_child);
    RUN_TEST(test_invalid_action);
    RUN_TEST(test_null_descriptor);
    RUN_TEST(test_invalid_condition);
    RUN_TEST(test_invalid_alignment);
    RUN_TEST(test_invalid_policy);
    RUN_TEST(test_sticky_error_and_reset);
    RUN_TEST(test_reset_open_tree);
    RUN_TEST(test_depth_boundary);
    RUN_TEST(test_depth_exceeded);
    RUN_TEST(test_null_builder);
    return UNITY_END();
}
