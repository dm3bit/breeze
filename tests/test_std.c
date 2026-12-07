// SPDX-License-Identifier: MIT
#include "breeze_std.h"
#include "unity.h"
#include "state.h"

#include <math.h>

typedef struct {
    bool gate;
    double time;
    uint32_t draw;
    unsigned draws;
    unsigned clock_reads;
    unsigned predicates;
} fixture_t;

static fixture_t a, b;
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* first;
static breeze_instance_t* second;

static bool predicate(void* context, const void* parameters)
{
    fixture_t* f = context;
    ++f->predicates;
    return f->gate == *(const bool*)parameters;
}

static double clock_seconds(void* context, const void* parameters)
{
    (void)parameters;
    fixture_t* f = context;
    ++f->clock_reads;
    return f->time;
}

static uint32_t random_u32(void* context, const void* parameters)
{
    (void)parameters;
    fixture_t* f = context;
    ++f->draws;
    return f->draw;
}

void setUp(void)
{
    a = (fixture_t){0};
    b = (fixture_t){0};
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    first = NULL;
    second = NULL;
}

void tearDown(void)
{
    breeze_instance_destroy(second);
    breeze_instance_destroy(first);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    builder = NULL;
    first = breeze_instance_create(tree, &a);
    second = breeze_instance_create(tree, &b);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_NOT_NULL(second);
}

static void expect(breeze_instance_t* instance, breeze_status_t expected)
{
    breeze_status_t result = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &result));
    TEST_ASSERT_EQUAL_INT(expected, result);
}

static const bool yes = true;
static const breeze_std_predicate_t gate = {.predicate = predicate, .parameters = &yes};
static const breeze_std_wait_time_t wait_two = {.duration = 2.0, .clock = clock_seconds};
static const breeze_std_random_wait_time_t wait_random = {
    .minimum = 2.0, .maximum = 6.0, .clock = clock_seconds, .random = random_u32,
};
static const breeze_std_random_chance_t half = {.probability = 0.5, .random = random_u32};

static void test_wait_until(void)
{
    TEST_ASSERT_TRUE(breeze_builder_wait_until(builder, &gate));
    build();
    expect(first, BREEZE_RUNNING);
    expect(first, BREEZE_RUNNING);
    a.gate = true;
    expect(first, BREEZE_SUCCESS);
    expect(second, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, a.predicates);
    TEST_ASSERT_EQUAL_UINT(1, b.predicates);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(second));
    TEST_ASSERT_EQUAL_UINT(1, b.predicates);
    b.gate = true;
    expect(second, BREEZE_SUCCESS);
}

static void test_wait_while(void)
{
    TEST_ASSERT_TRUE(breeze_builder_wait_while(builder, &gate));
    build();
    a.gate = true;
    expect(first, BREEZE_RUNNING);
    a.gate = false;
    expect(first, BREEZE_SUCCESS);
    expect(second, BREEZE_SUCCESS);
    a.gate = true;
    expect(first, BREEZE_RUNNING);
}

static void test_random_chance(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_chance(builder, &half));
    build();
    TEST_ASSERT_EQUAL_UINT(0, breeze_tree_get_instance_memory_size(tree));
    a.draw = UINT32_C(2147483647);
    expect(first, BREEZE_SUCCESS);
    a.draw = UINT32_C(2147483648);
    expect(first, BREEZE_FAILURE);
    a.draw = UINT32_MAX;
    expect(first, BREEZE_FAILURE);
    expect(second, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(3, a.draws);
    TEST_ASSERT_EQUAL_UINT(1, b.draws);
}

static void test_probability_endpoints(void)
{
    static const breeze_std_random_chance_t never = {.probability = 0, .random = random_u32};
    static const breeze_std_random_chance_t always = {.probability = 1, .random = random_u32};
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_random_chance(builder, &never));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_random_chance(builder, &always));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    a.draw = UINT32_MAX;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(0, a.draws);
}

static void test_wait_time(void)
{
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &wait_two));
    build();
    TEST_ASSERT_TRUE(breeze_tree_get_instance_memory_size(tree) == 2 * sizeof(double) + sizeof(breeze_action_state_t));
    a.time = 10;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, a.clock_reads);
    a.time = 11.99;
    expect(first, BREEZE_RUNNING);
    b.time = 100;
    expect(second, BREEZE_RUNNING);
    a.time = 12;
    expect(first, BREEZE_SUCCESS);
    expect(first, BREEZE_RUNNING);
    b.time = 105;
    expect(second, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(first));
    TEST_ASSERT_EQUAL_UINT(4, a.clock_reads);
    a.time = 100;
    expect(first, BREEZE_RUNNING);
    a.time = 102;
    expect(first, BREEZE_SUCCESS);
}

static void test_zero_and_invalid_clock(void)
{
    static const breeze_std_wait_time_t zero = {.duration = 0, .clock = clock_seconds};
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &zero));
    build();
    expect(first, BREEZE_SUCCESS);
    a.time = NAN;
    expect(first, BREEZE_FAILURE);
    a.time = INFINITY;
    expect(first, BREEZE_FAILURE);
    a.time = -1;
    expect(first, BREEZE_FAILURE);
    a.time = 1;
    expect(first, BREEZE_SUCCESS);
}

static void test_backwards_clock(void)
{
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &wait_two));
    build();
    a.time = 10;
    expect(first, BREEZE_RUNNING);
    a.time = 11;
    expect(first, BREEZE_RUNNING);
    a.time = 10.5;
    expect(first, BREEZE_FAILURE);
    expect(first, BREEZE_RUNNING);
    a.time = 12.5;
    expect(first, BREEZE_SUCCESS);
}

static void test_random_wait(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &wait_random));
    build();
    TEST_ASSERT_TRUE(breeze_tree_get_instance_memory_size(tree) == 3 * sizeof(double) + sizeof(breeze_action_state_t));
    a.draw = UINT32_C(2147483648); /* four seconds */
    expect(first, BREEZE_RUNNING);
    a.draw = 0;
    a.time = 3;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    a.time = 4;
    expect(first, BREEZE_SUCCESS);
    expect(first, BREEZE_RUNNING); /* new duration: two seconds */
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
    a.time = 6;
    expect(first, BREEZE_SUCCESS);
    b.draw = UINT32_MAX;
    expect(second, BREEZE_RUNNING);
    b.time = 5;
    expect(second, BREEZE_RUNNING);
    b.time = 6;
    expect(second, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, b.draws);
}

static void test_random_wait_abort(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &wait_random));
    build();
    a.draw = UINT32_MAX;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(first));
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    TEST_ASSERT_EQUAL_UINT(1, a.clock_reads);
    a.time = 100;
    a.draw = 0;
    expect(first, BREEZE_RUNNING);
    a.time = 102;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
}

static void test_equal_random_bounds(void)
{
    static const breeze_std_random_wait_time_t fixed = {
        .minimum = 2, .maximum = 2, .clock = clock_seconds, .random = random_u32,
    };
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &fixed));
    build();
    expect(first, BREEZE_RUNNING);
    a.time = 2;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(0, a.draws);
}

static void test_reactive_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, predicate, &yes));
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &wait_random));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    expect(first, BREEZE_RUNNING);
    a.time = 1;
    a.gate = true;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    a.time = 100;
    a.gate = false;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
    a.time = 102;
    expect(first, BREEZE_SUCCESS);
}

static void test_random_wait_invalid_clock(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &wait_random));
    build();
    a.time = NAN;
    expect(first, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(0, a.draws);
    a.time = 10;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    a.time = INFINITY;
    expect(first, BREEZE_FAILURE);
    a.time = 20;
    expect(first, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
    breeze_instance_destroy(first);
    first = NULL;
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
    TEST_ASSERT_EQUAL_UINT(4, a.clock_reads);
}

static void test_memory_chance_once(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_random_chance(builder, &half));
    TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &wait_two));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_EQUAL_UINT(0, a.draws);
    TEST_ASSERT_EQUAL_UINT(0, a.clock_reads);
    expect(first, BREEZE_RUNNING);
    a.draw = UINT32_MAX;
    a.time = 1;
    expect(first, BREEZE_RUNNING);
    a.time = 2;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    expect(first, BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
}

static void test_zero_random_duration(void)
{
    static const breeze_std_random_wait_time_t range = {
        .minimum = 0, .maximum = 5, .clock = clock_seconds, .random = random_u32,
    };
    TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &range));
    build();
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, a.draws);
    a.draw = UINT32_C(2147483648);
    expect(first, BREEZE_RUNNING);
    a.time = 2.5;
    expect(first, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, a.draws);
}

static void test_invalid_configuration(void)
{
    const breeze_std_random_chance_t bad_chance = {.probability = NAN, .random = random_u32};
    const breeze_std_random_wait_time_t bad_range = {
        .minimum = 4, .maximum = 2, .clock = clock_seconds, .random = random_u32,
    };
    const breeze_std_wait_time_t bad_time = {.duration = INFINITY, .clock = clock_seconds};
    const breeze_std_predicate_t bad_predicate = {0};
    TEST_ASSERT_FALSE(breeze_builder_wait_until(builder, &bad_predicate));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    TEST_ASSERT_FALSE(breeze_builder_wait_time(builder, &wait_two));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_wait_while(builder, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_random_chance(builder, &bad_chance));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_wait_time(builder, &bad_time));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_random_wait_time(builder, &bad_range));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_wait_until(builder, &gate));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_wait_until);
    RUN_TEST(test_wait_while);
    RUN_TEST(test_random_chance);
    RUN_TEST(test_probability_endpoints);
    RUN_TEST(test_wait_time);
    RUN_TEST(test_zero_and_invalid_clock);
    RUN_TEST(test_backwards_clock);
    RUN_TEST(test_random_wait);
    RUN_TEST(test_random_wait_abort);
    RUN_TEST(test_equal_random_bounds);
    RUN_TEST(test_reactive_preemption);
    RUN_TEST(test_random_wait_invalid_clock);
    RUN_TEST(test_memory_chance_once);
    RUN_TEST(test_zero_random_duration);
    RUN_TEST(test_invalid_configuration);
    return UNITY_END();
}
