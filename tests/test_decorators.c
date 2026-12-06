// SPDX-License-Identifier: MIT
#include "instance.h"
#include "unity.h"

typedef struct {
    breeze_status_t result;
    unsigned enters, ticks, successes, failures, aborts;
    bool gate;
} fixture_t;

static fixture_t f;
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* instance;

static void enter(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    ++((fixture_t*)context)->enters;
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    fixture_t* item = context;
    ++item->ticks;
    return item->result;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    (void)parameters;
    (void)state;
    fixture_t* item = context;
    if (reason == BREEZE_EXIT_SUCCESS) {
        ++item->successes;
    } else if (reason == BREEZE_EXIT_FAILURE) {
        ++item->failures;
    } else {
        ++item->aborts;
    }
}

static bool gate(void* context, const void* parameters)
{
    (void)parameters;
    return ((fixture_t*)context)->gate;
}

void setUp(void)
{
    f = (fixture_t){.result = BREEZE_SUCCESS, .gate = true};
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    instance = NULL;
}

void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void action(void)
{
    const breeze_action_desc_t desc = {.enter = enter, .tick = tick, .exit = exit_action};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}

static void end(void)
{
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
}

static void expect(breeze_status_t expected)
{
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void test_succeeder(void)
{
    TEST_ASSERT_TRUE(breeze_builder_succeeder(builder)); action(); end(); build();
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.result = BREEZE_FAILURE; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.enters);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
}

static void test_failer(void)
{
    TEST_ASSERT_TRUE(breeze_builder_failer(builder)); action(); end(); build();
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.result = BREEZE_SUCCESS; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
}

static void test_repeat_count_and_restart(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 3)); action(); end(); build();
    expect(BREEZE_RUNNING); TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    expect(BREEZE_RUNNING); TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    expect(BREEZE_SUCCESS); TEST_ASSERT_EQUAL_UINT32(3, f.successes);
    expect(BREEZE_RUNNING); TEST_ASSERT_EQUAL_UINT32(4, f.enters);
}

static void test_repeat_running_and_failure(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end(); build();
    expect(BREEZE_RUNNING);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    f.result = BREEZE_SUCCESS; expect(BREEZE_RUNNING); expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
}

static void test_retry_count_and_restart(void)
{
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 3)); action(); end(); build();
    f.result = BREEZE_FAILURE;
    expect(BREEZE_RUNNING); TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(3, f.failures);
    expect(BREEZE_RUNNING);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    f.result = BREEZE_FAILURE; expect(BREEZE_RUNNING);
}

static void test_abort_between_iterations(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end(); build();
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
    expect(BREEZE_RUNNING); expect(BREEZE_SUCCESS);
}

static void test_abort_active_child(void)
{
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 2)); action(); end(); build();
    f.result = BREEZE_FAILURE; expect(BREEZE_RUNNING);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.result = BREEZE_FAILURE; expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
}

static void test_reactive_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end(); end(); build();
    expect(BREEZE_RUNNING);
    f.gate = false; expect(BREEZE_FAILURE);
    f.gate = true; expect(BREEZE_RUNNING); expect(BREEZE_SUCCESS);
}

static void test_error_resets_progress(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end(); build();
    expect(BREEZE_RUNNING);
    f.result = (breeze_status_t)99;
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.result = BREEZE_SUCCESS; expect(BREEZE_RUNNING); expect(BREEZE_SUCCESS);
}

static void test_nested_parallel(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end();
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 3)); action(); end(); end(); build();
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING); expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(5, f.ticks);
}

static void test_limits_and_layout(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, SIZE_MAX));
    TEST_ASSERT_TRUE(breeze_builder_succeeder(builder));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL)); end(); end(); build();
    TEST_ASSERT_TRUE(tree->instance_memory_size == sizeof(breeze_repetition_state_t));
    TEST_ASSERT_TRUE(tree->nodes[1].state_offset == BREEZE_INVALID_STATE_OFFSET);
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    breeze_repetition_state_t* state = breeze_instance_state(instance, tree->nodes[0].state_offset);
    TEST_ASSERT_TRUE(state->completed == 2);
    state->completed = SIZE_MAX - 1;
    expect(BREEZE_SUCCESS);
    TEST_ASSERT_TRUE(state->completed == 0);
}

static void test_invalid_builder_and_tree(void)
{
    TEST_ASSERT_FALSE(breeze_builder_repeat(builder, 0));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_retry(builder, 0));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_failer(builder));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 1)); action();
    TEST_ASSERT_FALSE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    const breeze_node_t nodes[] = {
        {.type = BREEZE_NODE_REPEAT, .subtree_end = 2, .data.repetition_limit = 0},
        {.type = BREEZE_NODE_CONDITION, .subtree_end = 2, .data.condition.callback = gate},
    };
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tree_validate(nodes, 2));
}

static void test_single_attempt(void)
{
    TEST_ASSERT_TRUE(breeze_builder_retry(builder, 1)); action(); end(); build();
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_succeeder);
    RUN_TEST(test_failer);
    RUN_TEST(test_repeat_count_and_restart);
    RUN_TEST(test_repeat_running_and_failure);
    RUN_TEST(test_retry_count_and_restart);
    RUN_TEST(test_abort_between_iterations);
    RUN_TEST(test_abort_active_child);
    RUN_TEST(test_reactive_preemption);
    RUN_TEST(test_error_resets_progress);
    RUN_TEST(test_nested_parallel);
    RUN_TEST(test_limits_and_layout);
    RUN_TEST(test_invalid_builder_and_tree);
    RUN_TEST(test_single_attempt);
    return UNITY_END();
}
