// SPDX-License-Identifier: MIT
#include <stdint.h>

#include "unity.h"
#include "tree.h"

/* Exercise the actual private constructor used by the production builder. */
static breeze_error_t create_tree(
    const breeze_node_t* nodes, size_t count, breeze_tree_t** result
)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    return breeze_tree_create_with_allocator(nodes, count, &allocator, result);
}

static bool condition_true(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t action_success(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

static breeze_node_t make_action(breeze_node_index_t end)
{
    return (breeze_node_t) {
        .type = BREEZE_NODE_ACTION,
        .subtree_end = end,
        .data.action.desc = { .tick = action_success },
    };
}

static breeze_node_t make_condition(breeze_node_index_t end)
{
    return (breeze_node_t) {
        .type = BREEZE_NODE_CONDITION,
        .subtree_end = end,
        .data.condition.callback = condition_true,
    };
}

static breeze_node_t make_sequence(breeze_node_index_t end)
{
    return (breeze_node_t) {
        .type = BREEZE_NODE_SEQUENCE,
        .subtree_end = end,
        .data.composite.policy = BREEZE_COMPOSITE_MEMORY,
    };
}

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_single_action(void)
{
    const breeze_node_t nodes[] = {
        make_action(1),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_single_condition(void)
{
    const breeze_node_t nodes[] = {
        make_condition(1),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_nested_tree(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_SELECTOR, .subtree_end = 5,
          .data.composite.policy = BREEZE_COMPOSITE_REACTIVE },
        make_sequence(4),
        make_condition(3),
        make_action(4),
        make_action(5),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_parallel(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_PARALLEL, .subtree_end = 3,
          .data.parallel.policy = BREEZE_PARALLEL_ALL },
        make_action(2),
        make_action(3),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_inverter(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_INVERTER, .subtree_end = 2 },
        make_condition(2),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_empty_tree(void)
{
    const breeze_node_t node = {0};

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(&node, 0)
    );
}

static void test_null_nodes(void)
{
    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(NULL, 1)
    );
}

static void test_root_boundary(void)
{
    const breeze_node_t nodes[] = {
        make_action(1),
        make_action(2),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_non_increasing_boundary(void)
{
    const breeze_node_t nodes[] = {
        make_sequence(2),
        make_action(1),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_child_exceeds_parent_boundary(void)
{
    const breeze_node_t nodes[] = {
        make_sequence(5),
        make_sequence(4),
        make_sequence(5),
        make_action(4),
        make_action(5),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_empty_composite(void)
{
    const breeze_node_t nodes[] = {
        make_sequence(1),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_leaf_with_children(void)
{
    const breeze_node_t nodes[] = {
        make_action(2),
        make_condition(2),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_inverter_without_child(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_INVERTER, .subtree_end = 1 },
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_inverter_with_multiple_children(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_INVERTER, .subtree_end = 3 },
        make_condition(2),
        make_condition(3),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_STRUCTURE,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_missing_action_callback(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_ACTION, .subtree_end = 1 },
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_missing_condition_callback(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_CONDITION, .subtree_end = 1 },
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_invalid_node_type(void)
{
    breeze_node_t node = make_action(1);
    node.type = (breeze_node_type_t)255;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(&node, 1)
    );
}

static void test_invalid_composite_policy(void)
{
    breeze_node_t nodes[] = { make_sequence(2), make_action(2) };
    nodes[0].data.composite.policy = (breeze_composite_policy_t)255;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(nodes, 2)
    );
}

static void test_invalid_parallel_policy(void)
{
    const breeze_node_t nodes[] = {
        { .type = BREEZE_NODE_PARALLEL, .subtree_end = 2,
          .data.parallel.policy = (breeze_parallel_policy_t)255 },
        make_action(2),
    };

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(nodes, sizeof(nodes) / sizeof(nodes[0]))
    );
}

static void test_valid_action_state_alignment(void)
{
    breeze_node_t node = make_action(1);
    node.data.action.desc.state_size = sizeof(uint64_t);
    node.data.action.desc.state_alignment = _Alignof(uint64_t);

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(&node, 1)
    );
}

static void test_invalid_action_state_alignment(void)
{
    breeze_node_t node = make_action(1);
    node.data.action.desc.state_size = 16;
    node.data.action.desc.state_alignment = 3;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_UNSUPPORTED_ALIGNMENT,
        breeze_tree_validate(&node, 1)
    );
}

static void test_missing_action_state_alignment(void)
{
    breeze_node_t node = make_action(1);
    node.data.action.desc.state_size = 16;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_UNSUPPORTED_ALIGNMENT,
        breeze_tree_validate(&node, 1)
    );
}

static void test_alignment_without_action_state(void)
{
    breeze_node_t node = make_action(1);
    node.data.action.desc.state_alignment = 1;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_validate(&node, 1)
    );
}

static void test_unsupported_action_state_alignment(void)
{
    breeze_node_t node = make_action(1);
    node.data.action.desc.state_size = 16;
    node.data.action.desc.state_alignment = _Alignof(max_align_t) * 2u;

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_UNSUPPORTED_ALIGNMENT,
        breeze_tree_validate(&node, 1)
    );
}

static void test_maximum_depth(void)
{
    breeze_node_t nodes[BREEZE_MAX_TREE_DEPTH];
    const breeze_node_index_t count = BREEZE_MAX_TREE_DEPTH;

    for (size_t i = 0; i < count - 1u; ++i) {
        nodes[i] = make_sequence(count);
    }
    nodes[count - 1u] = make_action(count);

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_NONE,
        breeze_tree_validate(nodes, count)
    );
}

static void test_depth_limit_exceeded(void)
{
    breeze_node_t nodes[BREEZE_MAX_TREE_DEPTH + 1u];
    const breeze_node_index_t count = BREEZE_MAX_TREE_DEPTH + 1u;

    for (size_t i = 0; i < count - 1u; ++i) {
        nodes[i] = make_sequence(count);
    }
    nodes[count - 1u] = make_action(count);

    TEST_ASSERT_EQUAL_INT(
        BREEZE_ERROR_DEPTH_LIMIT,
        breeze_tree_validate(nodes, count)
    );
}

static void test_tree_creation(void)
{
    breeze_node_t nodes[] = { make_sequence(2), make_action(2) };
    breeze_tree_t* tree = NULL;

    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, create_tree(nodes, 2, &tree));
    TEST_ASSERT_NOT_NULL(tree);

    TEST_ASSERT_TRUE(breeze_tree_get_node_count(tree) == 2);

    breeze_tree_destroy(tree);
}

static void test_tree_owns_node_copy(void)
{
    breeze_node_t nodes[] = { make_sequence(2), make_action(2) };
    breeze_tree_t* tree = NULL;

    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, create_tree(nodes, 2, &tree));
    TEST_ASSERT_NOT_NULL(tree);

    TEST_ASSERT_TRUE(nodes != tree->nodes);
    nodes[0].subtree_end = 1;
    TEST_ASSERT_EQUAL_UINT32(2, tree->nodes[0].subtree_end);

    breeze_tree_destroy(tree);
}

static void test_tree_assigns_state_offsets(void)
{
    breeze_node_t nodes[] = { make_sequence(2), make_action(2) };
    breeze_tree_t* tree = NULL;

    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, create_tree(nodes, 2, &tree));
    TEST_ASSERT_NOT_NULL(tree);

    TEST_ASSERT_TRUE(tree->nodes[0].state_offset == 0);
    TEST_ASSERT_TRUE(tree->nodes[1].state_offset != BREEZE_INVALID_STATE_OFFSET);
    TEST_ASSERT_TRUE(tree->nodes[1].data.action.user_state_offset ==
                     BREEZE_INVALID_STATE_OFFSET);

    breeze_tree_destroy(tree);
}

static void test_invalid_tree_creation(void)
{
    const breeze_node_t node = make_sequence(1);
    breeze_tree_t* tree = NULL;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE,
                          create_tree(&node, 1, &tree));
    TEST_ASSERT_NULL(tree);
}

static void test_creation_with_null_result(void)
{
    const breeze_node_t node = make_action(1);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
                          create_tree(&node, 1, NULL));
}

static void test_destroy_null_tree(void)
{
    breeze_tree_destroy(NULL);
}

static void test_null_tree_node_count(void)
{
    TEST_ASSERT_TRUE(breeze_tree_get_node_count(NULL) == 0);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_single_action);
    RUN_TEST(test_single_condition);
    RUN_TEST(test_nested_tree);
    RUN_TEST(test_parallel);
    RUN_TEST(test_inverter);
    RUN_TEST(test_empty_tree);
    RUN_TEST(test_null_nodes);
    RUN_TEST(test_root_boundary);
    RUN_TEST(test_non_increasing_boundary);
    RUN_TEST(test_child_exceeds_parent_boundary);
    RUN_TEST(test_empty_composite);
    RUN_TEST(test_leaf_with_children);
    RUN_TEST(test_inverter_without_child);
    RUN_TEST(test_inverter_with_multiple_children);
    RUN_TEST(test_missing_action_callback);
    RUN_TEST(test_missing_condition_callback);
    RUN_TEST(test_invalid_node_type);
    RUN_TEST(test_invalid_composite_policy);
    RUN_TEST(test_invalid_parallel_policy);
    RUN_TEST(test_valid_action_state_alignment);
    RUN_TEST(test_invalid_action_state_alignment);
    RUN_TEST(test_missing_action_state_alignment);
    RUN_TEST(test_alignment_without_action_state);
    RUN_TEST(test_unsupported_action_state_alignment);
    RUN_TEST(test_maximum_depth);
    RUN_TEST(test_depth_limit_exceeded);
    RUN_TEST(test_tree_creation);
    RUN_TEST(test_tree_owns_node_copy);
    RUN_TEST(test_tree_assigns_state_offsets);
    RUN_TEST(test_invalid_tree_creation);
    RUN_TEST(test_creation_with_null_result);
    RUN_TEST(test_destroy_null_tree);
    RUN_TEST(test_null_tree_node_count);

    return UNITY_END();
}
