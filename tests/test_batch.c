// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "unity.h"
#include <stdint.h>
#include <stdlib.h>

typedef struct { unsigned ticks; bool invalid; size_t id; } agent_t;
static size_t order[16], order_count;
static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    agent_t* a = context;
    ++a->ticks;
    order[order_count++] = a->id;
    return a->invalid ? (breeze_status_t)99 : BREEZE_RUNNING;
}
static breeze_builder_t* builder;
static breeze_tree_t* tree;
static breeze_batch_storage_t view;
static agent_t agents[5];
void setUp(void)
{
    order_count = 0;
    builder = breeze_builder_create();
    const breeze_action_desc_t action = {.tick = tick};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &action));
    tree = breeze_builder_build(builder);
    view = (breeze_batch_storage_t){.stride = breeze_instance_get_storage_stride(tree), .slot_count = 5};
    view.base = malloc(view.stride * view.slot_count);
    TEST_ASSERT_NOT_NULL(view.base);
    for (size_t i = 0; i < 5; ++i) {
        agents[i] = (agent_t){.id = i};
        TEST_ASSERT_NOT_NULL(breeze_instance_init(tree, &agents[i], (unsigned char*)view.base + i * view.stride, view.stride));
    }
}
void tearDown(void)
{
    for (size_t i = 0; i < 5; ++i) breeze_instance_destroy((void*)((unsigned char*)view.base + i * view.stride));
    free(view.base);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}
static void test_range_and_errors(void)
{
    breeze_batch_result_t r[3];
    agents[2].invalid = true;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick_range(&view, 1, 3, r));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING, r[0].status);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_STATUS, r[1].error);
    TEST_ASSERT_EQUAL(BREEZE_FAILURE, r[1].status);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, r[2].error);
    TEST_ASSERT_EQUAL_UINT(0, agents[0].ticks);
    TEST_ASSERT_EQUAL_UINT(1, agents[3].ticks);
    agents[2].invalid = false;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick_range(&view, 2, 1, r));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING, r[0].status);
}
static void test_indexed_and_duplicates(void)
{
    const size_t indices[] = {4, 1, 4, 0};
    breeze_batch_result_t r[4];
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick_indexed(&view, indices, 4, r));
    for (size_t i = 0; i < 4; ++i) TEST_ASSERT_EQUAL(BREEZE_RUNNING, r[i].status);
    TEST_ASSERT_EQUAL_UINT(4, order_count);
    for (size_t i = 0; i < 4; ++i) TEST_ASSERT_EQUAL_UINT(indices[i], order[i]);
    TEST_ASSERT_EQUAL_UINT(2, agents[4].ticks);
    TEST_ASSERT_EQUAL_UINT(0, agents[2].ticks);
}
static void test_invalid_and_empty(void)
{
    const size_t indices[] = {0, 5};
    breeze_batch_result_t r[2] = {{BREEZE_ERROR_BUSY, BREEZE_SUCCESS}, {BREEZE_ERROR_BUSY, BREEZE_SUCCESS}};
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick_indexed(&view, indices, 2, r));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick_indexed(&view, NULL, 1, r));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick_range(&view, 4, 2, r));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick_range(&view, 0, 1, NULL));
    breeze_batch_storage_t bad = view;
    bad.slot_count = SIZE_MAX;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_tick_range(&bad, 0, 1, r));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick_range(&view, 5, 0, NULL));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick_indexed(&view, NULL, 0, NULL));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_BUSY, r[0].error);
    TEST_ASSERT_EQUAL_UINT(0, agents[0].ticks);
    TEST_ASSERT_EQUAL_UINT(0, order_count);
}
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_range_and_errors);
    RUN_TEST(test_indexed_and_duplicates);
    RUN_TEST(test_invalid_and_empty);
    return UNITY_END();
}
