// SPDX-License-Identifier: MIT
#include "breeze_inspect.h"
#include "unity.h"

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* instance;
static breeze_instance_t* other;
static unsigned calls;
static unsigned clocks;
static double now;
static bool gate;
static bool check_busy;
static breeze_status_t action_result;

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    instance = NULL;
    other = NULL;
    calls = clocks = 0;
    now = 0;
    gate = false;
    check_busy = false;
    action_result = BREEZE_RUNNING;
}

void tearDown(void)
{
    breeze_instance_destroy(other);
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void busy_check(void)
{
    if (check_busy) {
        breeze_node_state_info_t info = {.kind = BREEZE_INSPECT_STATE_COOLDOWN};
        breeze_inspect_child_state_t child = BREEZE_INSPECT_CHILD_FAILURE;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_BUSY, breeze_instance_inspect_node(instance, 0, &info));
        TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_STATE_COOLDOWN, info.kind);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_BUSY, breeze_instance_inspect_parallel_child(instance, 0, 0, &child));
        TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_CHILD_FAILURE, child);
    }
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    ++calls;
    busy_check();
    return action_result;
}

static void on_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)context;
    (void)parameters;
    (void)state;
    (void)reason;
    busy_check();
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++calls;
    return gate;
}

static double clock_seconds(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++clocks;
    return now;
}

static void leaf(void)
{
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &(breeze_action_desc_t){.tick = action, .exit = on_exit}));
}

static void end(void)
{
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
}

static breeze_node_state_info_t inspect(size_t index, breeze_inspect_state_kind_t kind)
{
    breeze_node_state_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_node(instance, index, &info));
    TEST_ASSERT_EQUAL_INT(kind, info.kind);
    return info;
}

static void tick(breeze_status_t expected)
{
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void abort_instance(void)
{
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
}

static void test_composite_and_action(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    leaf();
    end();
    build();
    gate = true;
    TEST_ASSERT_EQUAL_UINT64(SIZE_MAX, inspect(0, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
    inspect(1, BREEZE_INSPECT_STATE_NONE);
    TEST_ASSERT_FALSE(inspect(2, BREEZE_INSPECT_STATE_ACTION).state.action_active);
    TEST_ASSERT_EQUAL_UINT(0, calls);
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT64(2, inspect(0, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
    TEST_ASSERT_TRUE(inspect(2, BREEZE_INSPECT_STATE_ACTION).state.action_active);
    other = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(other);
    breeze_node_state_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_node(other, 2, &info));
    TEST_ASSERT_FALSE(info.state.action_active);
    TEST_ASSERT_EQUAL_UINT(2, calls);
    abort_instance();
    TEST_ASSERT_FALSE(inspect(2, BREEZE_INSPECT_STATE_ACTION).state.action_active);
    TEST_ASSERT_EQUAL_UINT64(SIZE_MAX, inspect(0, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
}

static void child_state(size_t ordinal, breeze_inspect_child_state_t expected)
{
    breeze_inspect_child_state_t state;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_parallel_child(instance, 0, ordinal, &state));
    TEST_ASSERT_EQUAL_INT(expected, state);
}

static void test_parallel_cache_and_busy(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    leaf();
    end();
    build();
    gate = true;
    check_busy = true;
    TEST_ASSERT_EQUAL_UINT64(2, inspect(0, BREEZE_INSPECT_STATE_PARALLEL).state.parallel_child_count);
    child_state(0, BREEZE_INSPECT_CHILD_PENDING);
    child_state(1, BREEZE_INSPECT_CHILD_PENDING);
    tick(BREEZE_RUNNING);
    child_state(0, BREEZE_INSPECT_CHILD_SUCCESS);
    child_state(1, BREEZE_INSPECT_CHILD_RUNNING);
    abort_instance();
    child_state(0, BREEZE_INSPECT_CHILD_PENDING);
    child_state(1, BREEZE_INSPECT_CHILD_PENDING);
    tick(BREEZE_RUNNING);
    action_result = BREEZE_SUCCESS;
    tick(BREEZE_SUCCESS);
    child_state(0, BREEZE_INSPECT_CHILD_PENDING);
    child_state(1, BREEZE_INSPECT_CHILD_PENDING);
}

static void test_parallel_failure_cache(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    leaf();
    end();
    build();
    tick(BREEZE_RUNNING);
    child_state(0, BREEZE_INSPECT_CHILD_FAILURE);
    child_state(1, BREEZE_INSPECT_CHILD_RUNNING);
    action_result = BREEZE_SUCCESS;
    tick(BREEZE_SUCCESS);
    child_state(0, BREEZE_INSPECT_CHILD_PENDING);
}

static void test_repetition_and_timeout(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 3));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 10));
    leaf();
    end();
    end();
    build();
    action_result = BREEZE_SUCCESS;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT64(1, inspect(0, BREEZE_INSPECT_STATE_TIMEOUT).state.evaluated);
    TEST_ASSERT_EQUAL_UINT64(1, inspect(1, BREEZE_INSPECT_STATE_REPETITION).state.completed);
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT64(2, inspect(1, BREEZE_INSPECT_STATE_REPETITION).state.completed);
    tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT64(0, inspect(0, BREEZE_INSPECT_STATE_TIMEOUT).state.evaluated);
    TEST_ASSERT_EQUAL_UINT64(0, inspect(1, BREEZE_INSPECT_STATE_REPETITION).state.completed);
}

static void test_timed_timeout(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 5, clock_seconds, NULL));
    leaf();
    end();
    build();
    TEST_ASSERT_FALSE(inspect(0, BREEZE_INSPECT_STATE_TIMEOUT_TIME).state.timeout_time.active);
    now = 10;
    tick(BREEZE_RUNNING);
    now = 12;
    tick(BREEZE_RUNNING);
    now = 99;
    breeze_node_state_info_t info = inspect(0, BREEZE_INSPECT_STATE_TIMEOUT_TIME);
    TEST_ASSERT_TRUE(info.state.timeout_time.active);
    TEST_ASSERT_TRUE(info.state.timeout_time.started == 10);
    TEST_ASSERT_TRUE(info.state.timeout_time.previous == 12);
    TEST_ASSERT_EQUAL_UINT(2, clocks);
    TEST_ASSERT_EQUAL_UINT(2, calls);
    tick(BREEZE_FAILURE);
    TEST_ASSERT_FALSE(inspect(0, BREEZE_INSPECT_STATE_TIMEOUT_TIME).state.timeout_time.active);
}

static void test_cooldown_ticks(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 3));
    leaf();
    end();
    build();
    action_result = BREEZE_SUCCESS;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT64(3, inspect(0, BREEZE_INSPECT_STATE_COOLDOWN).state.remaining);
    tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT64(2, inspect(0, BREEZE_INSPECT_STATE_COOLDOWN).state.remaining);
    abort_instance();
    TEST_ASSERT_EQUAL_UINT64(0, inspect(0, BREEZE_INSPECT_STATE_COOLDOWN).state.remaining);
}

static void test_cooldown_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5, clock_seconds, NULL));
    leaf();
    end();
    end();
    build();
    now = 10;
    tick(BREEZE_RUNNING);
    breeze_node_state_info_t info = inspect(2, BREEZE_INSPECT_STATE_COOLDOWN_TIME);
    TEST_ASSERT_TRUE(info.state.cooldown_time.running);
    TEST_ASSERT_FALSE(info.state.cooldown_time.cooling);
    now = 11;
    action_result = BREEZE_SUCCESS;
    tick(BREEZE_SUCCESS);
    now = 12;
    tick(BREEZE_FAILURE);
    now = 20;
    gate = true;
    tick(BREEZE_SUCCESS);
    info = inspect(2, BREEZE_INSPECT_STATE_COOLDOWN_TIME);
    TEST_ASSERT_TRUE(info.state.cooldown_time.cooling);
    TEST_ASSERT_FALSE(info.state.cooldown_time.running);
    TEST_ASSERT_TRUE(info.state.cooldown_time.started == 11);
    TEST_ASSERT_TRUE(info.state.cooldown_time.previous == 12);
    TEST_ASSERT_EQUAL_UINT(3, clocks);
    abort_instance();
    TEST_ASSERT_FALSE(inspect(2, BREEZE_INSPECT_STATE_COOLDOWN_TIME).state.cooldown_time.cooling);
}

static void test_reactive_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5, clock_seconds, NULL));
    TEST_ASSERT_TRUE(breeze_builder_succeeder(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    end();
    end();
    leaf();
    end();
    end();
    build();
    now = 10;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT64(2, inspect(0, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
    TEST_ASSERT_EQUAL_UINT64(6, inspect(2, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
    TEST_ASSERT_TRUE(inspect(6, BREEZE_INSPECT_STATE_ACTION).state.action_active);
    TEST_ASSERT_TRUE(inspect(3, BREEZE_INSPECT_STATE_COOLDOWN_TIME).state.cooldown_time.cooling);
    gate = true;
    now = 11;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT64(SIZE_MAX, inspect(2, BREEZE_INSPECT_STATE_COMPOSITE).state.running_child);
    TEST_ASSERT_FALSE(inspect(6, BREEZE_INSPECT_STATE_ACTION).state.action_active);
    TEST_ASSERT_TRUE(inspect(3, BREEZE_INSPECT_STATE_COOLDOWN_TIME).state.cooldown_time.cooling);
    TEST_ASSERT_EQUAL_UINT(1, clocks);
    abort_instance();
    TEST_ASSERT_FALSE(inspect(3, BREEZE_INSPECT_STATE_COOLDOWN_TIME).state.cooldown_time.cooling);
}

static void test_retry_and_error_reset(void)
{
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 5));
    leaf();
    end();
    build();
    action_result = BREEZE_FAILURE;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT64(1, inspect(0, BREEZE_INSPECT_STATE_REPETITION).state.completed);
    action_result = (breeze_status_t)99;
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT64(0, inspect(0, BREEZE_INSPECT_STATE_REPETITION).state.completed);
    TEST_ASSERT_FALSE(inspect(1, BREEZE_INSPECT_STATE_ACTION).state.action_active);
}

static void test_stateless_and_invalid(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    end();
    build();
    inspect(0, BREEZE_INSPECT_STATE_NONE);
    inspect(1, BREEZE_INSPECT_STATE_NONE);
    breeze_node_state_info_t info = {.kind = BREEZE_INSPECT_STATE_TIMEOUT, .state.evaluated = 42};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_inspect_node(NULL, 0, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_inspect_node(instance, SIZE_MAX, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_inspect_node(instance, 0, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_STATE_TIMEOUT, info.kind);
    TEST_ASSERT_EQUAL_UINT64(42, info.state.evaluated);
    breeze_inspect_child_state_t child = BREEZE_INSPECT_CHILD_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_inspect_parallel_child(instance, 0, 0, &child));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_CHILD_RUNNING, child);
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_composite_and_action);
    RUN_TEST(test_parallel_cache_and_busy);
    RUN_TEST(test_parallel_failure_cache);
    RUN_TEST(test_repetition_and_timeout);
    RUN_TEST(test_timed_timeout);
    RUN_TEST(test_cooldown_ticks);
    RUN_TEST(test_cooldown_history);
    RUN_TEST(test_reactive_preemption);
    RUN_TEST(test_retry_and_error_reset);
    RUN_TEST(test_stateless_and_invalid);
    return UNITY_END();
}
