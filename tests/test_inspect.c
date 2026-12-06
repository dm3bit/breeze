// SPDX-License-Identifier: MIT
#include "breeze_inspect.h"
#include "breeze_std.h"
#include "unity.h"
#include "tree.h"
#include <string.h>

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static unsigned calls;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++calls;
    return true;
}

static double clock_seconds(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++calls;
    return 0.0;
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    ++calls;
    return BREEZE_RUNNING;
}

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    calls = 0;
}

void tearDown(void)
{
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void leaf(void)
{
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
}

static void end(void)
{
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_reset(builder);
}

static breeze_node_info_t inspect(size_t index, breeze_inspect_kind_t kind, size_t end_index)
{
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(tree, index, &info));
    TEST_ASSERT_EQUAL_INT(kind, info.kind);
    TEST_ASSERT_EQUAL_UINT64(end_index, info.subtree_end);
    return info;
}

static void test_topology_and_leaves(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    leaf();
    const breeze_action_desc_t desc = {
        .tick = action, .state_size = sizeof(double), .state_alignment = _Alignof(double),
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    end();
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    leaf();
    leaf();
    end();
    end();
    build();
    TEST_ASSERT_EQUAL_UINT64(7, breeze_tree_get_node_count(tree));
    breeze_node_info_t info = inspect(0, BREEZE_INSPECT_SELECTOR, 7);
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_REACTIVE, info.config.composite_policy);
    info = inspect(1, BREEZE_INSPECT_SEQUENCE, 4);
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_MEMORY, info.config.composite_policy);
    TEST_ASSERT_FALSE(inspect(2, BREEZE_INSPECT_CONDITION, 3).has_state);
    info = inspect(3, BREEZE_INSPECT_ACTION, 4);
    TEST_ASSERT_TRUE(info.has_state);
    TEST_ASSERT_EQUAL_UINT64(sizeof(double), info.config.action.state_size);
    TEST_ASSERT_EQUAL_UINT64(_Alignof(double), info.config.action.state_alignment);
    info = inspect(4, BREEZE_INSPECT_PARALLEL, 7);
    TEST_ASSERT_EQUAL_INT(BREEZE_PARALLEL_ANY, info.config.parallel_policy);
    inspect(5, BREEZE_INSPECT_CONDITION, 6);
    inspect(6, BREEZE_INSPECT_CONDITION, 7);
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_stateless_decorators(void)
{
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_succeeder(builder));
    TEST_ASSERT_TRUE(breeze_builder_failer(builder));
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder));
    TEST_ASSERT_TRUE(breeze_builder_repeat_until_failure(builder));
    TEST_ASSERT_TRUE(breeze_builder_retry_until_success(builder));
    leaf();
    for (unsigned i = 0; i < 6; ++i) {
        end();
    }
    build();
    const breeze_inspect_kind_t kinds[] = {
        BREEZE_INSPECT_INVERTER, BREEZE_INSPECT_SUCCEEDER, BREEZE_INSPECT_FAILER,
        BREEZE_INSPECT_REPEAT_FOREVER, BREEZE_INSPECT_REPEAT_UNTIL_FAILURE,
        BREEZE_INSPECT_RETRY_UNTIL_SUCCESS, BREEZE_INSPECT_CONDITION,
    };
    for (size_t i = 0; i < sizeof(kinds) / sizeof(kinds[0]); ++i) {
        TEST_ASSERT_FALSE(inspect(i, kinds[i], 7).has_state);
    }
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_configured_decorators(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 7));
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 8));
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 9));
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 10));
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 1.5, clock_seconds, NULL));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 2.5, clock_seconds, NULL));
    leaf();
    for (unsigned i = 0; i < 6; ++i) {
        end();
    }
    build();
    const breeze_inspect_kind_t kinds[] = {
        BREEZE_INSPECT_REPEAT, BREEZE_INSPECT_RETRY, BREEZE_INSPECT_TIMEOUT,
        BREEZE_INSPECT_COOLDOWN, BREEZE_INSPECT_TIMEOUT_TIME, BREEZE_INSPECT_COOLDOWN_TIME,
    };
    for (size_t i = 0; i < 6; ++i) {
        const breeze_node_info_t info = inspect(i, kinds[i], 7);
        TEST_ASSERT_TRUE(info.has_state);
        if (i < 4) {
            TEST_ASSERT_EQUAL_UINT64(i + 7, info.config.count);
        } else {
            TEST_ASSERT_TRUE(info.config.duration == (i == 4 ? 1.5 : 2.5));
        }
    }
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_invalid_arguments(void)
{
    leaf();
    build();
    breeze_node_info_t info = {.kind = BREEZE_INSPECT_ACTION, .subtree_end = 42, .has_state = true};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tree_inspect_node(NULL, 0, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tree_inspect_node(tree, 1, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tree_inspect_node(tree, (size_t)-1, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tree_inspect_node(tree, 0, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_ACTION, info.kind);
    TEST_ASSERT_EQUAL_UINT64(42, info.subtree_end);
    TEST_ASSERT_TRUE(info.has_state);
}

static void test_standard_behavior_is_action(void)
{
    TEST_ASSERT_TRUE(breeze_builder_wait_until(builder, &(breeze_std_predicate_t){.predicate = condition}));
    build();
    const breeze_node_info_t info = inspect(0, BREEZE_INSPECT_ACTION, 1);
    TEST_ASSERT_TRUE(info.has_state);
    TEST_ASSERT_EQUAL_UINT64(0, info.config.action.state_size);
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_metadata_ownership(void)
{
    char name[] = "Guard";
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, name));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, UINT64_MAX));
    name[0] = 'X';
    leaf();
    leaf();
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Old"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "New"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 42));
    end();
    /* end() does not change the last appended node. */
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 43));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_tree_t* second = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(second);
    breeze_builder_reset(builder);
    breeze_node_info_t root = inspect(0, BREEZE_INSPECT_SEQUENCE, 3);
    TEST_ASSERT_EQUAL_STRING("Guard", root.name);
    TEST_ASSERT_EQUAL_UINT64(UINT64_MAX, root.id);
    breeze_node_info_t blank = inspect(1, BREEZE_INSPECT_CONDITION, 2);
    TEST_ASSERT_NULL(blank.name);
    TEST_ASSERT_EQUAL_UINT64(0, blank.id);
    breeze_node_info_t last = inspect(2, BREEZE_INSPECT_CONDITION, 3);
    TEST_ASSERT_EQUAL_STRING("New", last.name);
    TEST_ASSERT_EQUAL_UINT64(43, last.id);
    TEST_ASSERT_EQUAL_UINT64(2, tree->metadata->count);
    breeze_node_info_t other;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(second, 0, &other));
    TEST_ASSERT_TRUE(root.name != other.name);
    breeze_tree_destroy(tree);
    tree = second;
    TEST_ASSERT_EQUAL_STRING("Guard", other.name);
}

static void test_metadata_clear_and_growth(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Remove"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, NULL));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 1));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 0));
    for (size_t i = 0; i < 40; ++i) {
        leaf();
        TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, i + 1));
        if (i % 2u == 0) {
            TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, ""));
        }
    }
    end();
    build();
    TEST_ASSERT_EQUAL_UINT64(40, tree->metadata->count);
    TEST_ASSERT_NULL(inspect(0, BREEZE_INSPECT_SEQUENCE, 41).name);
    for (size_t i = 0; i < 40; ++i) {
        breeze_node_info_t info = inspect(i + 1, BREEZE_INSPECT_CONDITION, i + 2);
        TEST_ASSERT_EQUAL_UINT64(i + 1, info.id);
        if (i % 2u == 0) {
            TEST_ASSERT_EQUAL_STRING("", info.name);
        } else {
            TEST_ASSERT_NULL(info.name);
        }
    }
}

static void test_metadata_optional_and_invalid(void)
{
    TEST_ASSERT_FALSE(breeze_builder_set_node_name(NULL, "No"));
    TEST_ASSERT_FALSE(breeze_builder_set_node_id(builder, 1));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    TEST_ASSERT_FALSE(breeze_builder_set_node_name(builder, "No"));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_wait_until(builder, &(breeze_std_predicate_t){.predicate = condition}));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "WaitUntil"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, NULL));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 0));
    build();
    TEST_ASSERT_NULL(tree->metadata);
    TEST_ASSERT_NULL(inspect(0, BREEZE_INSPECT_ACTION, 1).name);
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_metadata_does_not_change_execution(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 7));
    leaf();
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Check"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, 7));
    end();
    build();
    TEST_ASSERT_EQUAL_UINT64(7, inspect(0, BREEZE_INSPECT_SEQUENCE, 2).id);
    TEST_ASSERT_EQUAL_UINT64(7, inspect(1, BREEZE_INSPECT_CONDITION, 2).id);
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(1, calls);
    breeze_instance_destroy(instance);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_topology_and_leaves);
    RUN_TEST(test_stateless_decorators);
    RUN_TEST(test_configured_decorators);
    RUN_TEST(test_invalid_arguments);
    RUN_TEST(test_standard_behavior_is_action);
    RUN_TEST(test_metadata_ownership);
    RUN_TEST(test_metadata_clear_and_growth);
    RUN_TEST(test_metadata_optional_and_invalid);
    RUN_TEST(test_metadata_does_not_change_execution);
    return UNITY_END();
}
