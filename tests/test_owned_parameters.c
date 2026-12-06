// SPDX-License-Identifier: MIT
#include "breeze_std.h"
#include "tree.h"
#include "unity.h"

#include <stdint.h>

typedef struct {
    max_align_t alignment;
    int value;
} parameter_t;

static bool condition(void* context, const void* parameters)
{
    const parameter_t* p = parameters;
    TEST_ASSERT_EQUAL_UINT(0, (uintptr_t)p % _Alignof(parameter_t));
    return p->value == *(const int*)context;
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)state;
    return condition(context, parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
}

static void expect(const breeze_tree_t* tree, void* context, breeze_status_t expected)
{
    breeze_instance_t* instance = breeze_instance_create(tree, context);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status = BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
    breeze_instance_destroy(instance);
}

void setUp(void) {}
void tearDown(void) {}

static void test_independent_builds(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    parameter_t p = {.value = 17};
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &p, sizeof(p)));
    breeze_action_desc_t desc = {.tick = action, .parameters = &p};
    TEST_ASSERT_TRUE(breeze_builder_action_copy(builder, &desc, sizeof(p)));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    p.value = 99;
    breeze_tree_t* first = breeze_builder_build(builder);
    breeze_tree_t* second = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_NOT_NULL(second);
    TEST_ASSERT_TRUE(first->owned_parameters != second->owned_parameters);
    breeze_builder_reset(builder);
    breeze_builder_destroy(builder);
    int expected = 17;
    expect(first, &expected, BREEZE_SUCCESS);
    breeze_tree_destroy(first);
    expect(second, &expected, BREEZE_SUCCESS);
    breeze_tree_destroy(second);
}

static void test_borrowed_unchanged(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    parameter_t p = {.value = 1};
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &p));
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    TEST_ASSERT_NULL(tree->owned_parameters);
    TEST_ASSERT_EQUAL_PTR(&p, tree->nodes[0].data.condition.parameters);
    breeze_builder_destroy(builder);
    p.value = 2;
    int expected = 2;
    expect(tree, &expected, BREEZE_SUCCESS);
    breeze_tree_destroy(tree);
}

static void test_invalid_and_reset(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    parameter_t p = {.value = 1};
    TEST_ASSERT_FALSE(breeze_builder_condition_copy(builder, condition, &p, 0));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    TEST_ASSERT_FALSE(breeze_builder_condition_copy(builder, condition, &p, sizeof(p)));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &p, sizeof(p)));
    TEST_ASSERT_FALSE(breeze_builder_condition_copy(builder, condition, &p, sizeof(p)));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_condition_copy(builder, condition, NULL, sizeof(p)));
    breeze_builder_destroy(builder);
}

static uint32_t random_zero(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return 0;
}

static void test_standard_config_snapshot(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    {
        breeze_std_random_chance_t config = {.probability = 1.0, .random = random_zero};
        TEST_ASSERT_TRUE(breeze_builder_random_chance(builder, &config));
        config.probability = 0.0;
    }
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    expect(tree, NULL, BREEZE_SUCCESS);
    breeze_tree_destroy(tree);
}

static bool char_condition(void* context, const void* parameters)
{
    (void)context;
    return *(const char*)parameters == 'x';
}

static void test_padding_growth_and_reuse(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    for (size_t i = 0; i < 40; ++i) {
        char c = 'x';
        parameter_t p = {.value = 42};
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, char_condition, &c, sizeof(c)));
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &p, sizeof(p)));
        c = 'y';
        p.value = 0;
    }
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_t* first = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_EQUAL_UINT(81, first->node_count);
    breeze_builder_reset(builder);
    const parameter_t p = {.value = 42};
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &p));
    breeze_tree_t* second = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(second);
    TEST_ASSERT_NULL(second->owned_parameters);
    TEST_ASSERT_EQUAL_UINT(0, second->owned_parameters_size);
    breeze_builder_destroy(builder);
    int expected = 42;
    expect(first, &expected, BREEZE_SUCCESS);
    expect(second, &expected, BREEZE_SUCCESS);
    breeze_tree_destroy(second);
    breeze_tree_destroy(first);
}

static void test_size_overflow(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    const char c = 'x';
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, char_condition, &c, sizeof(c)));
    /* The aggregate aligned size overflows before any source bytes are read. */
    TEST_ASSERT_FALSE(breeze_builder_condition_copy(builder, char_condition, &c, SIZE_MAX));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OVERFLOW, breeze_builder_get_error(builder));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    breeze_builder_destroy(builder);
}

typedef struct {
    bool gate;
    bool blocked;
    double now;
    unsigned draws;
} std_context_t;

static bool flag(void* context, const void* parameters)
{
    const std_context_t* f = context;
    return *(const bool*)parameters ? f->gate : f->blocked;
}

static double clock_seconds(void* context, const void* parameters)
{
    (void)parameters;
    return ((const std_context_t*)context)->now;
}

static uint32_t random_half(void* context, const void* parameters)
{
    (void)parameters;
    ++((std_context_t*)context)->draws;
    return UINT32_C(0x80000000);
}

static void expect_tick(breeze_instance_t* instance, breeze_status_t expected)
{
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static void test_standard_wait_config_snapshots(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    /* These nested objects remain borrowed, while the configurations expire. */
    const bool gate = true;
    const bool blocked = false;
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    {
        breeze_std_predicate_t pred = {.predicate = flag, .parameters = &gate};
        TEST_ASSERT_TRUE(breeze_builder_wait_until(builder, &pred));
        pred.parameters = &blocked;
        TEST_ASSERT_TRUE(breeze_builder_wait_while(builder, &pred));
        pred.predicate = NULL;
        breeze_std_wait_time_t wait = {.duration = 2.0, .clock = clock_seconds};
        TEST_ASSERT_TRUE(breeze_builder_wait_time(builder, &wait));
        wait.duration = 0.0;
        breeze_std_random_wait_time_t random = {
            .minimum = 1.0,
            .maximum = 3.0,
            .clock = clock_seconds,
            .random = random_half,
        };
        TEST_ASSERT_TRUE(breeze_builder_random_wait_time(builder, &random));
        random.minimum = 0.0;
        random.maximum = 0.0;
    }
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    std_context_t f = {.blocked = true};
    breeze_instance_t* instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
    expect_tick(instance, BREEZE_RUNNING);
    f.gate = true;
    expect_tick(instance, BREEZE_RUNNING);
    f.blocked = false;
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(0, f.draws);
    f.now = 2.0;
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1, f.draws);
    f.now = 3.9;
    expect_tick(instance, BREEZE_RUNNING);
    f.now = 4.0;
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, f.draws);
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_independent_builds);
    RUN_TEST(test_borrowed_unchanged);
    RUN_TEST(test_invalid_and_reset);
    RUN_TEST(test_standard_config_snapshot);
    RUN_TEST(test_padding_growth_and_reuse);
    RUN_TEST(test_size_overflow);
    RUN_TEST(test_standard_wait_config_snapshots);
    return UNITY_END();
}
