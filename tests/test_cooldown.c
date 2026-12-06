// SPDX-License-Identifier: MIT
#include "instance.h"
#include "unity.h"
#include <math.h>

typedef struct {
    breeze_status_t result;
    unsigned enters, ticks, successes, failures, aborts;
    bool gate;
    double now;
    unsigned samples;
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

static double clock_now(void* context, const void* parameters)
{
    fixture_t* item = context;
    ++item->samples;
    return item->now + (parameters ? *(const double*)parameters : 0.0);
}

static void test_tick_delay(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end(); build();
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
    expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    expect(BREEZE_SUCCESS);
}

static void test_failure_and_interruption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 3)); action(); end(); build();
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(4, f.enters);
}

static void test_time_boundary(void)
{
    static const double offset = 1.0;
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 2.0, clock_now, &offset));
    action(); end(); build();
    f.result = BREEZE_RUNNING; f.now = 10.0; expect(BREEZE_RUNNING);
    f.now = 20.0; expect(BREEZE_RUNNING);
    f.now = 21.0; f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    f.now = 22.5; expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    f.now = 23.0; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(6, f.samples);
    TEST_ASSERT_EQUAL_UINT32(4, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
}

static void test_bad_clock(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 2.0, clock_now, NULL));
    action(); end(); build();
    f.now = 10; expect(BREEZE_SUCCESS);
    f.now = 11; expect(BREEZE_FAILURE);
    f.now = NAN; expect(BREEZE_FAILURE);
    f.now = INFINITY; expect(BREEZE_FAILURE);
    f.now = -1; expect(BREEZE_FAILURE);
    f.now = 10.5; expect(BREEZE_FAILURE);
    f.now = 11.5; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    f.now = 12; f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.now = 13; expect(BREEZE_RUNNING);
    f.now = 12.5; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.now = 14; expect(BREEZE_RUNNING);
}

static void test_zero(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 0));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 0, clock_now, NULL));
    action(); end(); end(); build();
    expect(BREEZE_SUCCESS); expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(2, f.samples);
}

static void test_parallel_preserves_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end(); end(); build();
    expect(BREEZE_SUCCESS); expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
}

static void test_time_parallel_preserves_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 2, clock_now, NULL));
    action(); end(); end(); build();
    expect(BREEZE_SUCCESS); f.now = 1; expect(BREEZE_FAILURE);
    f.now = 2; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static void test_reactive_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end();
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5, clock_now, NULL)); action(); end();
    const breeze_action_desc_t desc = {.tick = running};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc)); end(); end(); build();
    f.gate = false; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    f.gate = true; expect(BREEZE_SUCCESS);
    f.gate = false; expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    f.now = 1; expect(BREEZE_FAILURE); /* Tick cooldown expired; time cooldown not. */
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(5, f.ticks);
}

static void test_independent_instances(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end(); build();
    fixture_t other = {.result = BREEZE_SUCCESS};
    breeze_instance_t* second = breeze_instance_create(tree, &other);
    TEST_ASSERT_NOT_NULL(second);
    expect(BREEZE_SUCCESS); expect(BREEZE_FAILURE);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(second, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1, other.ticks);
    breeze_instance_destroy(second);
}

static void test_invalid_configuration(void)
{
    TEST_ASSERT_FALSE(breeze_builder_cooldown_time(builder, -1, clock_now, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_cooldown_time(builder, NAN, clock_now, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_cooldown_time(builder, INFINITY, clock_now, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_cooldown_time(builder, 1, NULL, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 0));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 1, clock_now, NULL));
    action();
    const breeze_action_desc_t desc = {.tick = tick};
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
}

static breeze_status_t invalid(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return (breeze_status_t)99;
}

static void test_error_resets_history(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2)); action(); end();
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5, clock_now, NULL)); action(); end();
    const breeze_action_desc_t desc = {.tick = invalid};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc)); end(); build();
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_UINT32(2, f.ticks);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_UINT32(4, f.ticks);
}

static void test_time_running_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5, clock_now, NULL)); action(); end();
    end(); build();
    f.gate = false; f.result = BREEZE_RUNNING; f.now = 10; expect(BREEZE_RUNNING);
    f.gate = true; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    TEST_ASSERT_EQUAL_UINT32(1, f.samples);
    f.gate = false; f.now = 1; expect(BREEZE_RUNNING);
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(4, f.ticks);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tick_delay);
    RUN_TEST(test_failure_and_interruption);
    RUN_TEST(test_time_boundary);
    RUN_TEST(test_bad_clock);
    RUN_TEST(test_zero);
    RUN_TEST(test_parallel_preserves_history);
    RUN_TEST(test_time_parallel_preserves_history);
    RUN_TEST(test_reactive_history);
    RUN_TEST(test_independent_instances);
    RUN_TEST(test_invalid_configuration);
    RUN_TEST(test_error_resets_history);
    RUN_TEST(test_time_running_preemption);
    return UNITY_END();
}
