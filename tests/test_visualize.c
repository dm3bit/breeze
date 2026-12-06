// SPDX-License-Identifier: MIT
#include "breeze_visualize.h"
#include "unity.h"

#include <string.h>

static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_instance_t* instance;
static char output[16384];
static size_t used;
static size_t writes;
static size_t fail_at;
static unsigned calls;
static bool check_busy;
static double now;
static unsigned clock_calls;

static bool write_output(void* context, const char* data, size_t size)
{
    (void)context;
    ++writes;
    if (writes == fail_at || size >= sizeof(output) - used) {
        return false;
    }
    memcpy(output + used, data, size);
    used += size;
    output[used] = '\0';
    return true;
}

static void clear_output(void)
{
    used = writes = fail_at = 0;
    output[0] = '\0';
}

void setUp(void)
{
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = NULL;
    instance = NULL;
    calls = clock_calls = 0;
    now = 0.0;
    check_busy = false;
    clear_output();
}

void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++calls;
    return true;
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    ++calls;
    if (check_busy) {
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_BUSY,
            breeze_instance_visualize(instance, BREEZE_VISUALIZE_DOT, write_output, NULL));
        TEST_ASSERT_EQUAL_UINT(0, writes);
    }
    return BREEZE_RUNNING;
}

static double clock_seconds(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    ++clock_calls;
    return now;
}

static const breeze_action_desc_t desc = {.tick = action};

static void build(void)
{
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
}

static void test_structure_and_escaping(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Guard\"\\\n\033"));
    TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, UINT64_MAX));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_timeout(builder, 3));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_EQUAL_STRING("[0] MemorySequence \"Guard\\\"\\\\\\x0A\\x1B\" id=18446744073709551615\n"
        "  [1] Condition\n  [2] Timeout(3)\n    [3] Action\n", output);
    clear_output();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, "n0 -> n1;"));
    TEST_ASSERT_NOT_NULL(strstr(output, "n0 -> n2;"));
    TEST_ASSERT_NOT_NULL(strstr(output, "n2 -> n3;"));
    TEST_ASSERT_NULL(strstr(output, "n0 -> n3;"));
    TEST_ASSERT_NOT_NULL(strstr(output, "\\\\x0A\\\\x1B"));
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_instance_and_busy(void)
{
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    breeze_status_t status;
    check_busy = true;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_instance_visualize(instance, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, "running child=2"));
    TEST_ASSERT_NOT_NULL(strstr(output, "[current child]"));
    TEST_ASSERT_NOT_NULL(strstr(output, "[3] Condition [cached SUCCESS]"));
    TEST_ASSERT_NOT_NULL(strstr(output, "[4] Action | active [cached RUNNING]"));
    TEST_ASSERT_EQUAL_UINT(3, calls);
    clear_output();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_instance_visualize(instance, BREEZE_VISUALIZE_DOT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, "n2 -> n3 [label=\"cached SUCCESS\"]"));
    TEST_ASSERT_NOT_NULL(strstr(output, "fillcolor=\"palegreen\""));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    clear_output();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_instance_visualize(instance, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, "[4] Action | inactive [cached PENDING]"));
}

static void test_writer_failure_and_arguments(void)
{
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    build();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_visualize(NULL, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_instance_visualize(NULL, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_visualize(tree, (breeze_visualize_format_t)100, write_output, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, NULL, NULL));
    TEST_ASSERT_EQUAL_UINT(0, writes);
    fail_at = 2;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_WRITE_FAILED,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_output, NULL));
    TEST_ASSERT_EQUAL_UINT(2, writes);
    clear_output();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_output, NULL));
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

static void test_timed_and_repetition_state(void)
{
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_cooldown_time(builder, 5.0, clock_seconds, NULL));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_timeout_time(builder, 10.0, clock_seconds, NULL));
    TEST_ASSERT_TRUE(breeze_builder_repeat(builder, 4));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    build();
    breeze_status_t status;
    now = 10.0;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    now = 12.0;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_UINT(3, clock_calls);
    now = 100.0; /* Inspection must not use this unobserved clock value. */
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_instance_visualize(instance, BREEZE_VISUALIZE_TEXT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, "CooldownTime(5 s) | cooldown retained; observed elapsed=0 s"));
    TEST_ASSERT_NOT_NULL(strstr(output, "TimeoutTime(10 s) | active; observed elapsed=2 s"));
    TEST_ASSERT_NOT_NULL(strstr(output, "Repeat(4) | completed=2"));
    TEST_ASSERT_EQUAL_UINT(3, clock_calls);
    TEST_ASSERT_EQUAL_UINT(3, calls);
}

static void test_long_name_and_writer_boundaries(void)
{
    char long_name[2048];
    memset(long_name, 'a', sizeof(long_name) - 1);
    long_name[sizeof(long_name) - 1] = '\0';
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, NULL));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, long_name));
    build();
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_output, NULL));
    TEST_ASSERT_NOT_NULL(strstr(output, long_name));
    const size_t total_writes = writes;
    /* Test first, middle and final output rejection, including DOT trailer. */
    const size_t failures[] = {1, total_writes / 2, total_writes};
    for (size_t i = 0; i < sizeof(failures) / sizeof(failures[0]); ++i) {
        clear_output();
        fail_at = failures[i];
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_WRITE_FAILED,
            breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_output, NULL));
        TEST_ASSERT_EQUAL_UINT(fail_at, writes);
    }
    TEST_ASSERT_EQUAL_UINT(0, calls);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_structure_and_escaping);
    RUN_TEST(test_instance_and_busy);
    RUN_TEST(test_writer_failure_and_arguments);
    RUN_TEST(test_timed_and_repetition_state);
    RUN_TEST(test_long_name_and_writer_boundaries);
    return UNITY_END();
}
