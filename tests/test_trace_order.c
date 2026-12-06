// SPDX-License-Identifier: MIT
#include <breeze_trace.h>
#include <breeze_inspect.h>
#include "unity.h"

typedef struct {
    bool eligible;
    breeze_trace_event_t events[32];
    size_t count;
} fixture_t;
void setUp(void) {}
void tearDown(void) {}
static void record(const breeze_instance_t* i, const breeze_trace_event_t* e, void* ctx)
{
    (void)i;
    fixture_t* f = ctx;
    TEST_ASSERT_TRUE(f->count < 32);
    f->events[f->count++] = *e;
}
static breeze_status_t first(void* context, const void* parameters, void* state)
{
    (void)parameters; (void)state;
    return ((fixture_t*)context)->eligible ? BREEZE_SUCCESS : BREEZE_FAILURE;
}
static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context; (void)parameters; (void)state;
    return BREEZE_RUNNING;
}
static bool condition(void* context, const void* parameters)
{
    (void)parameters;
    return ((fixture_t*)context)->eligible;
}
static void expect(const fixture_t* f, size_t n, breeze_trace_kind_t kind, size_t index)
{
    TEST_ASSERT_TRUE(n < f->count);
    TEST_ASSERT_EQUAL(kind, f->events[n].kind);
    TEST_ASSERT_EQUAL_UINT64(index, f->events[n].index);
}
static void test_reactive_replacement_before_abort(void)
{
    if (!breeze_trace_supported()) return;
    fixture_t f = {0};
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE(breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_action(b, &(breeze_action_desc_t){.tick=first}));
    TEST_ASSERT_TRUE(breeze_builder_action(b, &(breeze_action_desc_t){.tick=running}));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* t = breeze_builder_build(b); TEST_ASSERT_NOT_NULL(t);
    breeze_builder_destroy(b);
    breeze_instance_t* i = breeze_instance_create(t,&f); TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_set_trace(i,record,&f));
    breeze_status_t result;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING,result);
    f.count=0; f.eligible=true;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result));
    TEST_ASSERT_EQUAL(BREEZE_SUCCESS,result);
    TEST_ASSERT_EQUAL_UINT64(10,f.count);
    expect(&f,0,BREEZE_TRACE_TICK_BEGIN,SIZE_MAX);
    expect(&f,1,BREEZE_TRACE_NODE_ENTER,0);
    expect(&f,2,BREEZE_TRACE_NODE_ENTER,1);
    expect(&f,3,BREEZE_TRACE_ACTION_ENTER,1);
    expect(&f,4,BREEZE_TRACE_ACTION_EXIT,1);
    TEST_ASSERT_EQUAL(BREEZE_EXIT_SUCCESS,f.events[4].reason);
    expect(&f,5,BREEZE_TRACE_NODE_RESULT,1);
    expect(&f,6,BREEZE_TRACE_SUBTREE_ABORT,2);
    expect(&f,7,BREEZE_TRACE_ACTION_EXIT,2);
    TEST_ASSERT_EQUAL(BREEZE_EXIT_ABORTED,f.events[7].reason);
    expect(&f,8,BREEZE_TRACE_NODE_RESULT,0);
    expect(&f,9,BREEZE_TRACE_TICK_END,SIZE_MAX);
    breeze_node_state_info_t info;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_inspect_node(i,2,&info));
    TEST_ASSERT_FALSE(info.state.action_active);
    breeze_instance_destroy(i); breeze_tree_destroy(t);
}
static void test_parallel_cached_failure_and_reset(void)
{
    if (!breeze_trace_supported()) return;
    fixture_t f={0};
    breeze_builder_t* b=breeze_builder_create(); TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE(breeze_builder_parallel(b,BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_condition(b,condition,NULL));
    TEST_ASSERT_TRUE(breeze_builder_action(b,&(breeze_action_desc_t){.tick=running}));
    TEST_ASSERT_TRUE(breeze_builder_action(b,&(breeze_action_desc_t){.tick=running}));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* t=breeze_builder_build(b); TEST_ASSERT_NOT_NULL(t);
    breeze_builder_destroy(b);
    breeze_instance_t* i=breeze_instance_create(t,&f); TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_set_trace(i,record,&f));
    breeze_status_t result;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING,result);
    /* Parallel caches the condition failure. Even after the predicate becomes true,
     * the cached failure must stay skipped until the activation resets. */
    f.count=0; f.eligible=true;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result));
    TEST_ASSERT_EQUAL(BREEZE_RUNNING,result);
    TEST_ASSERT_EQUAL_UINT64(8,f.count);
    expect(&f,2,BREEZE_TRACE_NODE_ENTER,2);
    expect(&f,4,BREEZE_TRACE_NODE_ENTER,3);
    f.count=0;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_abort(i));
    TEST_ASSERT_EQUAL_UINT64(3,f.count);
    expect(&f,0,BREEZE_TRACE_INSTANCE_RESET,SIZE_MAX);
    expect(&f,1,BREEZE_TRACE_ACTION_EXIT,2);
    expect(&f,2,BREEZE_TRACE_ACTION_EXIT,3);
    breeze_instance_destroy(i); breeze_tree_destroy(t);
}
static breeze_status_t decisive(void* context,const void* parameters,void* state)
{
    (void)parameters; (void)state;
    return ((fixture_t*)context)->eligible ? BREEZE_SUCCESS : BREEZE_RUNNING;
}
static void test_parallel_decisive_root_abort(void)
{
    if (!breeze_trace_supported()) return;
    fixture_t f={0}; breeze_builder_t* b=breeze_builder_create(); TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE(breeze_builder_parallel(b,BREEZE_PARALLEL_ANY));
    TEST_ASSERT_TRUE(breeze_builder_action(b,&(breeze_action_desc_t){.tick=decisive}));
    TEST_ASSERT_TRUE(breeze_builder_action(b,&(breeze_action_desc_t){.tick=running}));
    TEST_ASSERT_TRUE(breeze_builder_action(b,&(breeze_action_desc_t){.tick=running}));
    TEST_ASSERT_TRUE(breeze_builder_end(b));
    breeze_tree_t* t=breeze_builder_build(b); TEST_ASSERT_NOT_NULL(t); breeze_builder_destroy(b);
    breeze_instance_t* i=breeze_instance_create(t,&f); TEST_ASSERT_NOT_NULL(i);
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_set_trace(i,record,&f));
    breeze_status_t result;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result)); TEST_ASSERT_EQUAL(BREEZE_RUNNING,result);
    f.count=0; f.eligible=true;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_tick(i,&result)); TEST_ASSERT_EQUAL(BREEZE_SUCCESS,result);
    TEST_ASSERT_EQUAL_UINT64(10,f.count);
    expect(&f,2,BREEZE_TRACE_NODE_ENTER,1);
    expect(&f,3,BREEZE_TRACE_ACTION_EXIT,1); TEST_ASSERT_EQUAL(BREEZE_EXIT_SUCCESS,f.events[3].reason);
    expect(&f,4,BREEZE_TRACE_NODE_RESULT,1);
    expect(&f,5,BREEZE_TRACE_SUBTREE_ABORT,0);
    expect(&f,6,BREEZE_TRACE_ACTION_EXIT,2); TEST_ASSERT_EQUAL(BREEZE_EXIT_ABORTED,f.events[6].reason);
    expect(&f,7,BREEZE_TRACE_ACTION_EXIT,3); TEST_ASSERT_EQUAL(BREEZE_EXIT_ABORTED,f.events[7].reason);
    expect(&f,8,BREEZE_TRACE_NODE_RESULT,0);
    expect(&f,9,BREEZE_TRACE_TICK_END,SIZE_MAX);
    for (size_t j=0;j<3;++j) {
        breeze_inspect_child_state_t s;
        TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,breeze_instance_inspect_parallel_child(i,0,j,&s));
        TEST_ASSERT_EQUAL(BREEZE_INSPECT_CHILD_PENDING,s);
    }
    breeze_instance_destroy(i); breeze_tree_destroy(t);
}
int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_reactive_replacement_before_abort);
    RUN_TEST(test_parallel_cached_failure_and_reset);
    RUN_TEST(test_parallel_decisive_root_abort);
    return UNITY_END();
}
