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

static void test_tick_budget(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 3)); action(); end(); build();
    f.result = BREEZE_RUNNING;
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
    expect(BREEZE_RUNNING); expect(BREEZE_RUNNING);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
}

static void test_one_tick_and_failure(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 1)); action(); end(); build();
    f.result = BREEZE_FAILURE; expect(BREEZE_FAILURE);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    f.result = BREEZE_RUNNING; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(1, f.failures);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
}

static void test_time_boundary(void)
{
    static const double offset = 1.0;
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 2.0, clock_now, &offset));
    action(); end(); build();
    f.result = BREEZE_RUNNING; f.now = 10.0; expect(BREEZE_RUNNING);
    expect(BREEZE_RUNNING);
    f.now = 11.5; expect(BREEZE_RUNNING);
    f.now = 12.0; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(4, f.samples);
    TEST_ASSERT_EQUAL_UINT32(3, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.now = 20.0; expect(BREEZE_RUNNING);
    f.now = 21.0; f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.successes);
}

static void test_zero_duration(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 0.0, clock_now, NULL));
    action(); end(); build(); expect(BREEZE_FAILURE); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(0, f.enters);
    TEST_ASSERT_EQUAL_UINT32(0, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
    TEST_ASSERT_EQUAL_UINT32(2, f.samples);
}

static void test_invalid_clock(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 10.0, clock_now, NULL));
    action(); end(); build(); f.result = BREEZE_RUNNING;
    f.now = NAN; expect(BREEZE_FAILURE);
    f.now = INFINITY; expect(BREEZE_FAILURE);
    f.now = -1.0; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(0, f.ticks);
    f.now = 5.0; expect(BREEZE_RUNNING);
    f.now = 7.0; expect(BREEZE_RUNNING);
    f.now = 6.0; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.now = 1.0; expect(BREEZE_RUNNING);
    f.now = NAN; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
}

static void test_reactive_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 2.0, clock_now, NULL));
    action(); end(); end(); build();
    f.gate = false; f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    f.now = 1.0; f.gate = true; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    TEST_ASSERT_EQUAL_UINT32(1, f.samples);
    f.now = 100.0; f.gate = false; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
    f.now = 102.0; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
}

static void test_nested_progress_reset(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 2));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 3)); action(); end(); end(); build();
    f.result = BREEZE_SUCCESS;
    expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(4, f.successes);
    TEST_ASSERT_EQUAL_UINT32(0, f.aborts);
}

static void test_invalid_status_recovery(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 10.0, clock_now, NULL));
    action(); end(); build(); f.result = (breeze_status_t)99;
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
    f.result = BREEZE_RUNNING; f.now = 100.0; expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(2, f.enters);
}

static void test_independent_time(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 2.0, clock_now, NULL));
    action(); end(); build();
    fixture_t other = {.result = BREEZE_RUNNING, .now = 20.0};
    breeze_instance_t* second = breeze_instance_create(tree, &other);
    TEST_ASSERT_NOT_NULL(second);
    f.result = BREEZE_RUNNING; expect(BREEZE_RUNNING);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(second, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    f.now = 2.0; expect(BREEZE_FAILURE);
    other.now = 21.0;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(second, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    breeze_instance_destroy(second);
    TEST_ASSERT_EQUAL_UINT32(1, other.aborts);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
}

static void test_invalid_builder(void)
{
    TEST_ASSERT_FALSE(breeze_builder_timeout(builder, 0));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_timeout_time(builder, NAN, clock_now, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_timeout_time(builder, INFINITY, clock_now, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_timeout_time(builder, -1.0, clock_now, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_timeout_time(builder, 1.0, NULL, NULL));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 1));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 1.0, clock_now, NULL));
    action();
    const breeze_action_desc_t desc = {.tick = tick};
    TEST_ASSERT_FALSE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
}

static void test_time_abort_resets(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 2.0, clock_now, NULL));
    action(); end(); build(); f.result = BREEZE_RUNNING;
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT32(1, f.samples);
    f.now = 100.0; expect(BREEZE_RUNNING);
    f.now = 101.0; expect(BREEZE_RUNNING);
    f.now = 102.0; expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
}

static void test_parallel_child_cleanup(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 2));
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    action(); action(); end(); end(); build(); f.result = BREEZE_RUNNING;
    expect(BREEZE_RUNNING); expect(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT32(4, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(2, f.aborts);
    expect(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT32(4, f.enters);
    f.result = BREEZE_SUCCESS; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(2, f.successes);
}

static void test_selector_fallback(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 1.0, clock_now, NULL));
    action(); end();
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    end(); build(); f.result = BREEZE_RUNNING;
    expect(BREEZE_RUNNING); f.now = 1.0; expect(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT32(1, f.ticks);
    TEST_ASSERT_EQUAL_UINT32(1, f.aborts);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tick_budget);
    RUN_TEST(test_one_tick_and_failure);
    RUN_TEST(test_time_boundary);
    RUN_TEST(test_zero_duration);
    RUN_TEST(test_invalid_clock);
    RUN_TEST(test_reactive_preemption);
    RUN_TEST(test_nested_progress_reset);
    RUN_TEST(test_invalid_status_recovery);
    RUN_TEST(test_independent_time);
    RUN_TEST(test_invalid_builder);
    RUN_TEST(test_time_abort_resets);
    RUN_TEST(test_parallel_child_cleanup);
    RUN_TEST(test_selector_fallback);
    return UNITY_END();
}
