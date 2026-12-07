// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_std.h"
#include "bt11p5_4_dynamic.h"
#include "unity.h"

typedef struct {
    double now;
    unsigned enters, ticks, aborts, successes, draws, samples, conditions;
    bool gate;
    breeze_status_t result;
} context_t;

static context_t ctx;
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* instance;
static bt54_dynamic_t schedule;
static bool scheduled;
static breeze_scheduler_t* wake;

void setUp(void)
{
    ctx = (context_t){.gate = true, .result = BREEZE_RUNNING};
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    instance = NULL;
    scheduled = false;
}

void tearDown(void)
{
    if (scheduled) bt54_destroy(&schedule);
    breeze_scheduler_destroy(wake);
    wake = NULL;
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static double clock_now(void* context, const void* parameters)
{
    (void)parameters;
    context_t* c = context;
    ++c->samples;
    return c->now;
}

static uint32_t random_half(void* context, const void* parameters)
{
    (void)parameters;
    ++((context_t*)context)->draws;
    return UINT32_C(0x80000000);
}

static bool gate(void* context, const void* parameters)
{
    (void)parameters;
    context_t* c = context;
    ++c->conditions;
    return c->gate;
}

static void enter(void* context, const void* parameters, void* state)
{
    (void)parameters;
    ++((context_t*)context)->enters;
    *(unsigned*)state = 0;
}

static breeze_status_t action_tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    context_t* c = context;
    ++c->ticks;
    ++*(unsigned*)state;
    return c->result;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    (void)parameters;
    context_t* c = context;
    TEST_ASSERT_TRUE(*(unsigned*)state > 0);
    if (reason == BREEZE_EXIT_ABORTED) ++c->aborts;
    if (reason == BREEZE_EXIT_SUCCESS) ++c->successes;
}

static void action(void)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = action_tick, .exit = exit_action,
        .state_size = sizeof(unsigned), .state_alignment = _Alignof(unsigned),
    };
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &ctx);
    TEST_ASSERT_NOT_NULL(instance);
}

static void tick_at(double now, breeze_status_t expected)
{
    ctx.now = now;
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void start_schedule(uint32_t period)
{
    const bt51_slot_t slot = {.period = period, .phase = 0};
    TEST_ASSERT_TRUE(bt54_init(&schedule, &slot, 1));
    scheduled = true;
}

static void collect(uint64_t frame, double now, bool expected_due, breeze_status_t expected)
{
    size_t due = SIZE_MAX, written = SIZE_MAX;
    ctx.now = now;
    TEST_ASSERT_TRUE(bt54_collect(&schedule, frame, &due, 1, &written));
    TEST_ASSERT_EQUAL_UINT(expected_due ? 1u : 0u, written);
    if (expected_due) {
        TEST_ASSERT_EQUAL_UINT(0, due);
        tick_at(now, expected);
    }
}

static void test_wait_irregular_and_migration(void)
{
    const breeze_std_wait_time_t config = {.duration = 1.0, .clock = clock_now};
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &config));
    build(); start_schedule(1);
    collect(0, 10.0, true, BREEZE_RUNNING);
    collect(1, 10.125, true, BREEZE_RUNNING);
    TEST_ASSERT_TRUE(bt54_set_period(&schedule, 0, 30));
    collect(10, 10.5, false, BREEZE_RUNNING);
    collect(30, 10.875, true, BREEZE_RUNNING);
    collect(59, 11.0, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, ctx.samples);
    collect(60, 11.25, true, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(4, ctx.samples);
    TEST_ASSERT_TRUE(bt54_set_period(&schedule, 0, 1));
    collect(61, 11.5, true, BREEZE_RUNNING);
    collect(62, 12.5, true, BREEZE_SUCCESS);
}

static void test_random_wait_single_draw(void)
{
    const breeze_std_random_wait_time_t config = {
        .minimum = 1.0, .maximum = 3.0, .clock = clock_now, .random = random_half,
    };
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &config));
    build();
    tick_at(2.0, BREEZE_RUNNING);
    tick_at(2.0, BREEZE_RUNNING);
    tick_at(3.875, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, ctx.draws);
    tick_at(5.0, BREEZE_SUCCESS);
    tick_at(10.0, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, ctx.draws);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    tick_at(20.0, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, ctx.draws);
    tick_at(22.0, BREEZE_SUCCESS);
}

static void test_timeout_delayed_abort(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 1.0, clock_now, NULL));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build(); start_schedule(1);
    collect(0, 0.0, true, BREEZE_RUNNING);
    collect(1, 0.25, true, BREEZE_RUNNING);
    TEST_ASSERT_TRUE(bt54_set_period(&schedule, 0, 30));
    collect(29, 1.0, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(0, ctx.aborts);
    ctx.result = BREEZE_SUCCESS;
    collect(30, 1.5, true, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    TEST_ASSERT_EQUAL_UINT(1, ctx.enters);
    TEST_ASSERT_EQUAL_UINT(1, ctx.aborts);
    TEST_ASSERT_EQUAL_UINT(0, ctx.successes);
    collect(60, 2.0, true, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, ctx.enters);
    TEST_ASSERT_EQUAL_UINT(1, ctx.successes);
}

static void test_cooldown_elapsed(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 1.0, clock_now, NULL));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build();
    ctx.result = BREEZE_SUCCESS;
    tick_at(4.0, BREEZE_SUCCESS);
    tick_at(4.875, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(1, ctx.ticks);
    tick_at(5.5, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    tick_at(5.5, BREEZE_FAILURE);
}

static void test_tick_timeout_not_elapsed(void)
{
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 3));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build();
    tick_at(0.0, BREEZE_RUNNING);
    tick_at(100.0, BREEZE_RUNNING);
    tick_at(200.0, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(3, ctx.ticks);
    TEST_ASSERT_EQUAL_UINT(1, ctx.aborts);
}

static void test_tick_cooldown_not_elapsed(void)
{
    TEST_ASSERT_TRUE(breeze_builder_cooldown(builder, 2));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build();
    ctx.result = BREEZE_SUCCESS;
    tick_at(0.0, BREEZE_SUCCESS);
    tick_at(100.0, BREEZE_FAILURE);
    tick_at(200.0, BREEZE_FAILURE);
    tick_at(200.0, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
}

static void test_repeat_not_elapsed(void)
{
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 3));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build();
    ctx.result = BREEZE_SUCCESS;
    tick_at(0.0, BREEZE_RUNNING);
    tick_at(100.0, BREEZE_RUNNING);
    tick_at(1000.0, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(3, ctx.ticks);
}

static void test_reactive_migration_and_cancel(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    action(); TEST_ASSERT_TRUE(breeze_builder_end(builder)); build(); start_schedule(30);
    collect(0, 0.0, true, BREEZE_RUNNING);
    collect(10, 0.125, false, BREEZE_RUNNING);
    TEST_ASSERT_TRUE(bt54_set_period(&schedule, 0, 1));
    collect(11, 0.25, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, ctx.enters);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    TEST_ASSERT_TRUE(bt54_set_period(&schedule, 0, 30));
    ctx.gate = false;
    collect(12, 0.375, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, ctx.conditions);
    TEST_ASSERT_EQUAL_UINT(0, ctx.aborts);
    collect(30, 0.5, true, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(3, ctx.conditions);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    TEST_ASSERT_EQUAL_UINT(1, ctx.aborts);
    ctx.gate = true;
    collect(60, 1.0, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, ctx.enters);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(2, ctx.aborts);
}

static void test_skipped_deadlines_one_tick(void)
{
    action(); build(); start_schedule(2);
    collect(0, 0.0, true, BREEZE_RUNNING);
    collect(101, 2.0, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    TEST_ASSERT_EQUAL_UINT(1, ctx.enters);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1, ctx.aborts);
}

static void wake_collect(uint64_t frame, double now, bool expected_due, breeze_status_t status)
{
    size_t due = SIZE_MAX, written = SIZE_MAX;
    ctx.now = now;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_collect(wake, frame, &due, 1, &written, BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(expected_due ? 1u : 0u, written);
    if (expected_due) { TEST_ASSERT_EQUAL_UINT(0, due); tick_at(now, status); }
}

static void test_sleep_running_action(void)
{
    action(); build();
    const breeze_schedule_slot_t slot = {1, 0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_create_dynamic(&slot, 1, &slot.period, 1, NULL, &wake));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_enable_wake(wake));
    wake_collect(0, 0, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_set_awake(wake, 0, false));
    wake_collect(10, 1, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(0, ctx.aborts);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_request(wake, 0));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_request(wake, 0));
    wake_collect(11, 2, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, ctx.enters);
    TEST_ASSERT_EQUAL_UINT(2, ctx.ticks);
    wake_collect(12, 3, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_set_awake(wake, 0, true));
    wake_collect(13, 4, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, ctx.enters);
    TEST_ASSERT_EQUAL_UINT(3, ctx.ticks);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1, ctx.aborts);
}

static void test_sleep_wait_time(void)
{
    const breeze_std_wait_time_t config = {.duration = 1.0, .clock = clock_now};
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &config));
    build();
    const breeze_schedule_slot_t slot = {30, 0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_create_dynamic(&slot, 1, &slot.period, 1, NULL, &wake));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_enable_wake(wake));
    wake_collect(0, 0, true, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_set_awake(wake, 0, false));
    wake_collect(30, 1, false, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, ctx.samples);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_request(wake, 0));
    wake_collect(31, 1.25, true, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, ctx.samples);
    wake_collect(60, 2, false, BREEZE_RUNNING);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_wait_irregular_and_migration);
    RUN_TEST(test_random_wait_single_draw);
    RUN_TEST(test_timeout_delayed_abort);
    RUN_TEST(test_cooldown_elapsed);
    RUN_TEST(test_tick_timeout_not_elapsed);
    RUN_TEST(test_tick_cooldown_not_elapsed);
    RUN_TEST(test_repeat_not_elapsed);
    RUN_TEST(test_reactive_migration_and_cancel);
    RUN_TEST(test_skipped_deadlines_one_tick);
    RUN_TEST(test_sleep_running_action);
    RUN_TEST(test_sleep_wait_time);
    return UNITY_END();
}
