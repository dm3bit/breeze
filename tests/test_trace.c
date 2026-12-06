// SPDX-License-Identifier: MIT
#include "breeze_trace.h"
#include "breeze_inspect.h"
#include "unity.h"


typedef struct {
    breeze_trace_event_t events[64];
    size_t count;
    breeze_status_t next;
} fixture_t;

void setUp(void) {}
void tearDown(void) {}

static void sink(const breeze_instance_t* instance, const breeze_trace_event_t* event, void* context)
{
    fixture_t* f = context;
    TEST_ASSERT_TRUE(f->count < 64);
    f->events[f->count++] = *event;
    breeze_node_state_info_t info;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_BUSY, breeze_instance_inspect_node(instance, 0, &info));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_BUSY, breeze_instance_set_trace((breeze_instance_t*)instance, NULL, NULL));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_BUSY, breeze_instance_abort((breeze_instance_t*)instance));
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_BUSY, breeze_tick((breeze_instance_t*)instance, &status));
    TEST_ASSERT_EQUAL(BREEZE_SUCCESS, status);
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    return ((fixture_t*)context)->next;
}

static breeze_tree_t* tree(bool timeout)
{
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    if (timeout) TEST_ASSERT_TRUE(breeze_builder_timeout(b, 2));
    const breeze_action_desc_t desc = {.tick = action};
    TEST_ASSERT_TRUE(breeze_builder_action(b, &desc));
    if (timeout) TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* t = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(t);
    breeze_builder_destroy(b);
    return t;
}

static void event(const fixture_t* f, size_t n, breeze_trace_kind_t kind, size_t index)
{
    TEST_ASSERT_TRUE(n < f->count);
    TEST_ASSERT_EQUAL(kind, f->events[n].kind);
    TEST_ASSERT_EQUAL_UINT64(index, f->events[n].index);
}

static void test_capability_and_lifecycle(void)
{
    fixture_t f = {.next = BREEZE_RUNNING};
    breeze_tree_t* t = tree(false);
    breeze_instance_t* i = breeze_instance_create(t, &f);
    TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, breeze_instance_set_trace(NULL, sink, &f));
    breeze_error_t err = breeze_instance_set_trace(i, sink, &f);
    TEST_ASSERT_EQUAL(breeze_trace_supported() ? BREEZE_ERROR_NONE : BREEZE_ERROR_UNSUPPORTED_FEATURE, err);
    breeze_status_t status;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(i, &status));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING, status);
    if (breeze_trace_supported()) {
        TEST_ASSERT_EQUAL_UINT64(5, f.count);
        event(&f, 0, BREEZE_TRACE_TICK_BEGIN, SIZE_MAX);
        event(&f, 1, BREEZE_TRACE_NODE_ENTER, 0);
        event(&f, 2, BREEZE_TRACE_ACTION_ENTER, 0);
        event(&f, 3, BREEZE_TRACE_NODE_RESULT, 0);
        TEST_ASSERT_EQUAL(BREEZE_RUNNING, f.events[3].status);
        event(&f, 4, BREEZE_TRACE_TICK_END, SIZE_MAX);
        f.count = 0;
        f.next = BREEZE_SUCCESS;
        TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(i, &status));
        TEST_ASSERT_EQUAL_UINT64(5, f.count);
        event(&f, 2, BREEZE_TRACE_ACTION_EXIT, 0);
        TEST_ASSERT_EQUAL(BREEZE_EXIT_SUCCESS, f.events[2].reason);
        event(&f, 3, BREEZE_TRACE_NODE_RESULT, 0);
        TEST_ASSERT_EQUAL(BREEZE_SUCCESS, f.events[3].status);
    } else {
        TEST_ASSERT_EQUAL_UINT64(0, f.count);
    }
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_instance_set_trace(i, NULL, NULL));
    f.count = 0;
    breeze_instance_destroy(i);
    TEST_ASSERT_EQUAL_UINT64(0, f.count);
    breeze_tree_destroy(t);
}

static void test_timeout_and_error(void)
{
    if (!breeze_trace_supported()) return;
    fixture_t f = {.next = BREEZE_RUNNING};
    breeze_tree_t* t = tree(true);
    breeze_instance_t* i = breeze_instance_create(t, &f);
    TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_instance_set_trace(i, sink, &f));
    breeze_status_t status;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(i, &status));
    f.count = 0;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(i, &status));
    TEST_ASSERT_EQUAL(BREEZE_FAILURE, status);
    TEST_ASSERT_EQUAL_UINT64(8, f.count);
    event(&f, 3, BREEZE_TRACE_NODE_RESULT, 1);
    event(&f, 4, BREEZE_TRACE_SUBTREE_ABORT, 1);
    event(&f, 5, BREEZE_TRACE_ACTION_EXIT, 1);
    TEST_ASSERT_EQUAL(BREEZE_EXIT_ABORTED, f.events[5].reason);
    event(&f, 6, BREEZE_TRACE_NODE_RESULT, 0);
    f.count = 0;
    f.next = (breeze_status_t)99;
    status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_STATUS, breeze_tick(i, &status));
    TEST_ASSERT_EQUAL(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT64(9, f.count);
    event(&f, 4, BREEZE_TRACE_NODE_RESULT, 1);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_STATUS, f.events[4].error);
    event(&f, 5, BREEZE_TRACE_NODE_RESULT, 0);
    event(&f, 6, BREEZE_TRACE_INSTANCE_RESET, SIZE_MAX);
    event(&f, 7, BREEZE_TRACE_ACTION_EXIT, 1);
    event(&f, 8, BREEZE_TRACE_TICK_END, SIZE_MAX);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_STATUS, f.events[8].error);
    f.count = 0;
    breeze_instance_destroy(i);
    TEST_ASSERT_EQUAL_UINT64(1, f.count);
    event(&f, 0, BREEZE_TRACE_INSTANCE_RESET, SIZE_MAX);
    breeze_tree_destroy(t);
}

static void test_independent_sinks_and_explicit_abort(void)
{
    if (!breeze_trace_supported()) return;
    fixture_t a = {.next = BREEZE_RUNNING};
    fixture_t b = {.next = BREEZE_RUNNING};
    breeze_tree_t* t = tree(false);
    breeze_instance_t* ia = breeze_instance_create(t, &a);
    breeze_instance_t* ib = breeze_instance_create(t, &b);
    TEST_ASSERT_NOT_NULL(ia);
    TEST_ASSERT_NOT_NULL(ib);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_instance_set_trace(ia, sink, &a));
    breeze_status_t status;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(ib, &status));
    TEST_ASSERT_EQUAL_UINT64(0, a.count);
    TEST_ASSERT_EQUAL_UINT64(0, b.count);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_tick(ia, &status));
    TEST_ASSERT_EQUAL_UINT64(5, a.count);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_instance_set_trace(ib, sink, &b));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, breeze_instance_abort(ib));
    TEST_ASSERT_EQUAL_UINT64(2, b.count);
    event(&b, 0, BREEZE_TRACE_INSTANCE_RESET, SIZE_MAX);
    event(&b, 1, BREEZE_TRACE_ACTION_EXIT, 0);
    TEST_ASSERT_EQUAL(BREEZE_EXIT_ABORTED, b.events[1].reason);
    TEST_ASSERT_EQUAL_UINT64(5, a.count);
    a.count = 0;
    breeze_instance_destroy(ia);
    TEST_ASSERT_EQUAL_UINT64(2, a.count);
    event(&a, 0, BREEZE_TRACE_INSTANCE_RESET, SIZE_MAX);
    event(&a, 1, BREEZE_TRACE_ACTION_EXIT, 0);
    breeze_instance_destroy(ib);
    breeze_tree_destroy(t);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_capability_and_lifecycle);
    RUN_TEST(test_timeout_and_error);
    RUN_TEST(test_independent_sinks_and_explicit_abort);
    return UNITY_END();
}
