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

typedef bool (*open_fn)(breeze_builder_t*);

static const open_fn policies[] = {
    breeze_builder_repeat_forever,
    breeze_builder_repeat_until_failure,
    breeze_builder_retry_until_success,
};

static void test_repeat_forever(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder)); action(); end(); build();
    for (unsigned i = 0; i < 100; ++i) {
        expect(BREEZE_RUNNING);
        TEST_ASSERT_EQUAL_UINT32(i + 1, f.ticks);
    }
    TEST_ASSERT_EQUAL_UINT32(100, f.successes);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(101, f.enters);
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
    f.result = BREEZE_SUCCESS; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(102, f.enters);
}

static void test_repeat_until_failure(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat_until_failure(builder)); action(); end(); build();
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.successes);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.result = BREEZE_FAILURE; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(4, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
    expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(4, f.enters);
}

static void test_retry_until_success(void)
{
    TEST_ASSERT_TRUE(breeze_builder_retry_until_success(builder)); action(); end(); build();
    f.result = BREEZE_FAILURE;
    for (unsigned i = 0; i < 100; ++i) {
        expect(BREEZE_RUNNING);
        TEST_ASSERT_EQUAL_UINT32(i + 1, f.ticks);
    }
    TEST_ASSERT_EQUAL_UINT32(100, f.failures);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(101, f.enters);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
    f.result = BREEZE_FAILURE; expect(BREEZE_RUNNING);
}

static void test_stateless_layout(void)
{
    for (size_t i = 0; i < sizeof(policies) / sizeof(policies[0]); ++i) {
        TEST_ASSERT_TRUE(policies[i](builder));
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL)); end(); build();
        TEST_ASSERT_TRUE(tree->instance_memory_size == 0);
        TEST_ASSERT_TRUE(tree->stateful_node_count == 0);
        TEST_ASSERT_NULL(tree->stateful_nodes);
        TEST_ASSERT_TRUE(tree->nodes[0].state_offset == BREEZE_INVALID_STATE_OFFSET);
        expect(i == 2 ? BREEZE_SUCCESS : BREEZE_RUNNING);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
        breeze_instance_destroy(instance); instance = NULL;
        breeze_tree_destroy(tree); tree = NULL;
        breeze_builder_reset(builder);
    }
}

static void test_abort_and_restart(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder)); action(); end(); build();
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(3, f.enters);
}

static void test_reactive_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_retry_until_success(builder)); action(); end(); end(); build();
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.gate = false; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.gate = true; f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
}

static void test_timeout_and_nested_progress(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 3));
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 2)); action(); end(); end(); end(); build();
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(3, f.successes);
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
    const breeze_repetition_state_t* state = breeze_instance_state(instance, tree->nodes[2].state_offset);
    TEST_ASSERT_TRUE(state->completed == 0);
    expect(BREEZE_RUNNING); TEST_ASSERT_TRUE(state->completed == 1);
    expect(BREEZE_RUNNING); TEST_ASSERT_TRUE(state->completed == 0);
}

static void test_timeout_active_action(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 2));
    TEST_ASSERT_TRUE(breeze_builder_retry_until_success(builder)); action(); end(); end(); build();
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    expect(BREEZE_RUNNING); TEST_ASSERT_EQUAL_UINT32(2, f.enters);
}

static void test_cooldown_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 1));
    TEST_ASSERT_TRUE(breeze_builder_repeat_forever(builder));
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end(); end(); end(); build();
    expect(BREEZE_FAILURE); /* Timeout interrupts after child's success. */
    TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    expect(BREEZE_FAILURE); TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    expect(BREEZE_FAILURE); TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
}

static void test_error_propagation(void)
{
    for (size_t i = 0; i < sizeof(policies) / sizeof(policies[0]); ++i) {
        TEST_ASSERT_TRUE(policies[i](builder)); action(); end(); build();
        f.result = (breeze_status_t)99;
        const unsigned aborted = f.aborts;
        breeze_status_t status = BREEZE_SUCCESS;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
        TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
        TEST_ASSERT_EQUAL_UINT32(aborted + 1, f.aborts);
        f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
        breeze_instance_destroy(instance); instance = NULL;
        breeze_tree_destroy(tree); tree = NULL;
        breeze_builder_reset(builder);
    }
}

static void test_invalid_structure(void)
{
    for (size_t i = 0; i < sizeof(policies) / sizeof(policies[0]); ++i) {
        TEST_ASSERT_FALSE(policies[i](NULL));
        TEST_ASSERT_TRUE(policies[i](builder));
        TEST_ASSERT_FALSE(breeze_builder_end(builder));
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(policies[i](builder)); action();
        TEST_ASSERT_FALSE(breeze_builder_condition(builder, gate, NULL));
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
        breeze_builder_reset(builder);
    }
    const breeze_node_t invalid[] = {
        {.type = BREEZE_NODE_REPEAT_FOREVER, .subtree_end = 1},
    };
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_tree_validate(invalid, 1));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_repeat_forever);
    RUN_TEST(test_repeat_until_failure);
    RUN_TEST(test_retry_until_success);
    RUN_TEST(test_stateless_layout);
    RUN_TEST(test_abort_and_restart);
    RUN_TEST(test_reactive_preemption);
    RUN_TEST(test_timeout_and_nested_progress);
    RUN_TEST(test_timeout_active_action);
    RUN_TEST(test_cooldown_history);
    RUN_TEST(test_error_propagation);
    RUN_TEST(test_invalid_structure);
    return UNITY_END();
}
