// SPDX-License-Identifier: MIT
#include "unity.h"
#include "runtime.h"

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* instance;
static unsigned exits[8];
static size_t exit_count;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static void on_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)context;
    (void)state;
    TEST_ASSERT_EQUAL_INT(BREEZE_EXIT_ABORTED, reason);
    TEST_ASSERT_TRUE(exit_count < sizeof(exits) / sizeof(exits[0]));
    exits[exit_count++] = *(const unsigned*)parameters;
}

static void add_action(const unsigned* id)
{
    const breeze_action_desc_t desc = {
        .tick = running,
        .exit = on_exit,
        .parameters = id,
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    instance = NULL;
    exit_count = 0;
}

void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
}

static void test_empty_index(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_NULL(tree->stateful_nodes);
    TEST_ASSERT_TRUE(tree->stateful_node_count == 0);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 0);
}

static void test_dense_index(void)
{
    static const unsigned ids[] = {1, 2};
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    add_action(&ids[0]);
    add_action(&ids[1]);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_NULL(tree->stateful_nodes);
    TEST_ASSERT_TRUE(tree->stateful_node_count == 3);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 2);
    TEST_ASSERT_EQUAL_UINT32(1, exits[0]);
    TEST_ASSERT_EQUAL_UINT32(2, exits[1]);
}

static void test_sparse_subtree_boundaries(void)
{
    static const unsigned ids[] = {1, 2, 3};
    /* Parallel: action, inverter(action), condition, action, condition.
     * Stateful indices: 0, 1, 3, 5. */
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    add_action(&ids[0]);
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    add_action(&ids[1]);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    add_action(&ids[2]);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_NOT_NULL(tree->stateful_nodes);
    TEST_ASSERT_TRUE(tree->stateful_node_count == 4);
    const breeze_node_index_t expected[] = {0, 1, 3, 5};
    for (size_t i = 0; i < 4; ++i) {
        TEST_ASSERT_EQUAL_UINT32(expected[i], tree->stateful_nodes[i]);
        if (i != 0) {
            breeze_action_state_t* state = breeze_instance_state(instance, tree->nodes[expected[i]].state_offset);
            TEST_ASSERT_FALSE(state->active);
        }
    }
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    /* Exercise the internal range primitive directly with its busy guard.
     * The parent Parallel will be reset by the subsequent whole-tree abort. */
    instance->busy = true;
    breeze_runtime_abort_subtree(instance, 4); /* Empty range between indexed nodes. */
    breeze_runtime_abort_subtree(instance, 6); /* Empty range past the final indexed node. */
    TEST_ASSERT_TRUE(exit_count == 0);
    breeze_runtime_abort_subtree(instance, 2); /* Stateless root with stateful descendant. */
    breeze_runtime_abort_subtree(instance, 2);
    instance->busy = false;
    TEST_ASSERT_TRUE(exit_count == 1);
    TEST_ASSERT_EQUAL_UINT32(2, exits[0]);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 3);
    TEST_ASSERT_EQUAL_UINT32(1, exits[1]);
    TEST_ASSERT_EQUAL_UINT32(3, exits[2]);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 6);
    TEST_ASSERT_EQUAL_UINT32(1, exits[3]);
    TEST_ASSERT_EQUAL_UINT32(2, exits[4]);
    TEST_ASSERT_EQUAL_UINT32(3, exits[5]);
}

static void test_dense_subtrees_in_mixed_tree(void)
{
    static const unsigned ids[] = {1, 2, 3, 4};
    /* Dense ranges at the beginning and end of the explicit index,
     * separated by a stateless hole and a stateless-only subtree. */
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    add_action(&ids[0]);                       /* 1 */
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL)); /* 2 */
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL)); /* 3 */
    add_action(&ids[1]);                       /* 4 */
    add_action(&ids[2]);                       /* 5 */
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL)); /* 6 */
    add_action(&ids[3]);                       /* 7 */
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_NOT_NULL(tree->stateful_nodes);
    TEST_ASSERT_TRUE(tree->stateful_node_count == 6);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);

    instance->busy = true;
    breeze_runtime_abort_subtree(instance, 3);
    breeze_runtime_abort_subtree(instance, 3);
    TEST_ASSERT_TRUE(exit_count == 2);
    TEST_ASSERT_EQUAL_UINT32(2, exits[0]);
    TEST_ASSERT_EQUAL_UINT32(3, exits[1]);
    breeze_runtime_abort_subtree(instance, 6);
    TEST_ASSERT_TRUE(exit_count == 2);
    breeze_runtime_abort_subtree(instance, 7); /* Last index entry. */
    TEST_ASSERT_TRUE(exit_count == 3);
    TEST_ASSERT_EQUAL_UINT32(4, exits[2]);
    instance->busy = false;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 4);
    TEST_ASSERT_EQUAL_UINT32(1, exits[3]);

    /* Both Parallel records must be reset; all actions must reactivate. */
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_TRUE(exit_count == 8);
    for (size_t i = 0; i < 4; ++i) {
        TEST_ASSERT_EQUAL_UINT32(ids[i], exits[i + 4]);
    }
}

static void test_index_ownership(void)
{
    static const unsigned id = 1;
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    add_action(&id);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    breeze_tree_t* second = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(second);
    TEST_ASSERT_NOT_NULL(second->stateful_nodes);
    TEST_ASSERT_TRUE(second->stateful_nodes != tree->stateful_nodes);
    breeze_builder_reset(builder);
    breeze_tree_destroy(second);
    TEST_ASSERT_TRUE(tree->stateful_node_count == 1);
    TEST_ASSERT_EQUAL_UINT32(1, tree->stateful_nodes[0]);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_empty_index);
    RUN_TEST(test_dense_index);
    RUN_TEST(test_sparse_subtree_boundaries);
    RUN_TEST(test_dense_subtrees_in_mixed_tree);
    RUN_TEST(test_index_ownership);
    return UNITY_END();
}
