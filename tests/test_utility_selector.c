// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_inspect.h"
#include "breeze_visualize.h"
#include "unity.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    double scores[400];
    size_t scored[800], visited[800], score_count, visit_count;
    size_t running, success, aborts;
    size_t events[1600], event_count;
} fixture_t;
static fixture_t f;
static size_t ids[400];
static breeze_builder_t* builder;
static breeze_tree_t *tree, *composed;
static breeze_instance_t* instance;

static double score(void* context, const void* params)
{
    fixture_t* c = context;
    size_t id = *(const size_t*)params;
    TEST_ASSERT_TRUE(c->score_count < 800);
    c->scored[c->score_count++] = id;
    return c->scores[id];
}
static breeze_status_t action(void* context, const void* params, void* state)
{
    (void)state;
    fixture_t* c = context;
    size_t id = *(const size_t*)params;
    TEST_ASSERT_TRUE(c->visit_count < 800);
    c->visited[c->visit_count++] = id;
    c->events[c->event_count++] = id;
    return id == c->running ? BREEZE_RUNNING : id == c->success ? BREEZE_SUCCESS : BREEZE_FAILURE;
}
static void leave(void* context, const void* params, void* state, breeze_exit_reason_t reason)
{
    (void)state;
    fixture_t* c = context;
    if (reason == BREEZE_EXIT_ABORTED) {
        ++c->aborts;
        c->events[c->event_count++] = 400 + *(const size_t*)params;
    }
}
static void begin(void)
{
    const breeze_utility_selector_desc_t desc = {BREEZE_COMPOSITE_MEMORY, 0};
    TEST_ASSERT_TRUE(breeze_builder_utility_selector(builder, &desc));
}
static void add(size_t id)
{
    const breeze_action_desc_t desc = {.tick=action,.exit=leave,.parameters=&ids[id]};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}
static void add_scored(size_t id, size_t ordinal)
{
    add(id);
    TEST_ASSERT_TRUE(breeze_builder_set_child_utility(builder, ordinal, score, &ids[id]));
}
static void finish(void)
{
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
}
static void tick(breeze_status_t expected)
{
    breeze_status_t actual;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &actual));
    TEST_ASSERT_EQUAL_INT(expected, actual);
}
void setUp(void)
{
    f = (fixture_t){.running=SIZE_MAX,.success=SIZE_MAX};
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    tree = composed = NULL; instance = NULL;
    for (size_t i = 0; i < 400; ++i) ids[i] = i;
}
void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(composed);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}
static void test_snapshot_fallback_and_ties(void)
{
    begin();
    for (size_t i = 0; i < 5; ++i) add_scored(i,i);
    finish();
    f.scores[0]=2; f.scores[1]=4; f.scores[2]=2; f.scores[3]=0; f.scores[4]=-1;
    f.running=1;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(5, f.score_count);
    for (size_t i=0;i<5;++i) TEST_ASSERT_EQUAL_UINT(i,f.scored[i]);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[0]);
    f.scores[2]=100; f.scores[0]=-1; f.scores[3]=200;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(5,f.score_count);
    f.running=SIZE_MAX; f.success=2;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(5,f.visit_count);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[2]);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[3]);
    TEST_ASSERT_EQUAL_UINT(2,f.visited[4]);
    TEST_ASSERT_EQUAL_UINT(5,f.score_count);
    f.success=3; tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(10,f.score_count);
    TEST_ASSERT_EQUAL_UINT(3,f.visited[5]);
}
static void test_invalid_and_ineligible(void)
{
    begin(); add_scored(0,0); add_scored(1,1); finish();
    tick(BREEZE_FAILURE); TEST_ASSERT_EQUAL_UINT(0,f.visit_count);
    f.scores[0]=DBL_MAX; f.scores[1]=NAN;
    breeze_status_t status=BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_UTILITY,breeze_tick(instance,&status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING,status);
    TEST_ASSERT_EQUAL_UINT(0,f.visit_count);
    f.scores[1]=INFINITY;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_UTILITY,breeze_tick(instance,&status));
    f.scores[1]=-INFINITY;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_UTILITY,breeze_tick(instance,&status));
    f.scores[1]=DBL_MIN; f.success=1;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[0]); TEST_ASSERT_EQUAL_UINT(1,f.visited[1]);
}
static void test_cancel_and_inspection(void)
{
    begin(); add_scored(0,0); add_scored(1,1); finish();
    f.scores[0]=2; f.scores[1]=1; f.running=0;
    tick(BREEZE_RUNNING);
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tree_inspect_node(tree,0,&info));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_UTILITY_SELECTOR,info.kind);
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_MEMORY,info.config.composite_policy);
    breeze_node_state_info_t state;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_instance_inspect_node(instance,0,&state));
    TEST_ASSERT_EQUAL_UINT(1,state.state.running_child);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1,f.aborts);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_instance_inspect_node(instance,0,&state));
    TEST_ASSERT_TRUE(state.state.running_child==SIZE_MAX);
    f.scores[1]=3; f.success=1; tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(4,f.score_count);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[1]);
}
static void test_owned_composition(void)
{
    begin();
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder,BREEZE_COMPOSITE_MEMORY));
    add(0); TEST_ASSERT_TRUE(breeze_builder_end(builder));
    size_t id=0;
    TEST_ASSERT_TRUE(breeze_builder_set_child_utility_copy(builder,0,score,&id,sizeof(id)));
    add(1); id=1;
    TEST_ASSERT_TRUE(breeze_builder_set_child_utility_copy(builder,1,score,&id,sizeof(id)));
    id=399;
    finish(); breeze_instance_destroy(instance); instance=NULL;
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder,BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder,tree));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    composed=breeze_builder_build(builder); TEST_ASSERT_NOT_NULL(composed);
    breeze_tree_destroy(tree); tree=NULL; breeze_builder_reset(builder);
    instance=breeze_instance_create(composed,&f); TEST_ASSERT_NOT_NULL(instance);
    f.scores[0]=2; f.scores[1]=1; f.success=0;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(0,f.scored[0]); TEST_ASSERT_EQUAL_UINT(1,f.scored[1]);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[0]);
}
static void test_validation(void)
{
    const breeze_utility_selector_desc_t reactive={BREEZE_COMPOSITE_REACTIVE,-1};
    TEST_ASSERT_FALSE(breeze_builder_utility_selector(builder,&reactive));
    breeze_builder_reset(builder);
    const breeze_utility_selector_desc_t nan_threshold={BREEZE_COMPOSITE_REACTIVE,NAN};
    TEST_ASSERT_FALSE(breeze_builder_utility_selector(builder,&nan_threshold));
    breeze_builder_reset(builder);
    const breeze_utility_selector_desc_t inf_threshold={BREEZE_COMPOSITE_REACTIVE,INFINITY};
    TEST_ASSERT_FALSE(breeze_builder_utility_selector(builder,&inf_threshold));
    breeze_builder_reset(builder);
    const breeze_utility_selector_desc_t threshold={BREEZE_COMPOSITE_MEMORY,1};
    TEST_ASSERT_FALSE(breeze_builder_utility_selector(builder,&threshold));
    breeze_builder_reset(builder); begin(); add(0);
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE,breeze_builder_get_error(builder));
    breeze_builder_reset(builder); begin(); add(0);
    TEST_ASSERT_FALSE(breeze_builder_set_child_utility(builder,1,score,&ids[0]));
    breeze_builder_reset(builder); begin(); add(0);
    TEST_ASSERT_FALSE(breeze_builder_set_child_utility_copy(builder,0,score,NULL,1));
}
static void test_wide_heap(void)
{
    begin();
    for (size_t i=0;i<301;++i) {add_scored(i,i); f.scores[i]=(double)(i%17+1);}
    finish(); tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(301,f.visit_count);
    TEST_ASSERT_EQUAL_UINT(301,f.score_count);
    size_t pos=0;
    for (size_t rank=17;rank>0;--rank) {
        for (size_t i=0;i<301;++i) {
            if (i%17+1==rank) TEST_ASSERT_EQUAL_UINT(i,f.visited[pos++]);
        }
    }
    TEST_ASSERT_EQUAL_UINT(301,pos);
}
typedef struct { size_t calls, fail_at, live; } tracker_t;

static void* allocate(void* context, size_t size)
{
    tracker_t* t = context;
    if (++t->calls == t->fail_at) return NULL;
    void* p = malloc(size);
    if (p) ++t->live;
    return p;
}

static void* resize(void* context, void* p, size_t old_size, size_t new_size)
{
    (void)old_size;
    tracker_t* t = context;
    if (++t->calls == t->fail_at) return NULL;
    return realloc(p, new_size);
}

static void release(void* context, void* p, size_t size)
{
    (void)size;
    tracker_t* t = context;
    TEST_ASSERT_TRUE(t->live > 0);
    --t->live;
    free(p);
}

static void configure_owned(void)
{
    begin(); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_set_child_utility_copy(builder,0,score,&ids[0],sizeof(ids[0])));
    TEST_ASSERT_TRUE(breeze_builder_set_child_utility_copy(builder,1,score,&ids[1],sizeof(ids[1])));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
}
static void test_allocator_failures(void)
{
    tracker_t tracker={0};
    const breeze_allocator_t allocator={&tracker,allocate,resize,release};
    configure_owned();
    tree=breeze_builder_build_with_allocator(builder,&allocator); TEST_ASSERT_NOT_NULL(tree);
    const size_t calls=tracker.calls;
    breeze_tree_destroy(tree); tree=NULL; TEST_ASSERT_EQUAL_UINT(0,tracker.live);
    for (size_t fail=1;fail<=calls;++fail) {
        tracker=(tracker_t){.fail_at=fail};
        tree=breeze_builder_build_with_allocator(builder,&allocator);
        TEST_ASSERT_NULL(tree); TEST_ASSERT_EQUAL_UINT(0,tracker.live);
        breeze_builder_reset(builder); configure_owned();
    }
    tracker=(tracker_t){0};
    tree=breeze_builder_build_with_allocator(builder,&allocator); TEST_ASSERT_NOT_NULL(tree);
    instance=breeze_instance_create_with_allocator(tree,&f,&allocator); TEST_ASSERT_NOT_NULL(instance);
    size_t before=tracker.calls; f.scores[0]=1; f.scores[1]=2; f.success=1;
    tick(BREEZE_SUCCESS); TEST_ASSERT_EQUAL_UINT(before,tracker.calls);
    breeze_instance_destroy(instance); instance=NULL;
    breeze_tree_destroy(tree); tree=NULL; TEST_ASSERT_EQUAL_UINT(0,tracker.live);
    breeze_builder_destroy(builder);
    builder=breeze_builder_create_with_allocator(&allocator); TEST_ASSERT_NOT_NULL(builder);
    begin(); add(0);
    tracker.fail_at=tracker.calls+2; /* table succeeds; owned copy fails */
    TEST_ASSERT_FALSE(breeze_builder_set_child_utility_copy(builder,0,score,&ids[0],sizeof(ids[0])));
    breeze_builder_destroy(builder); builder=NULL; TEST_ASSERT_EQUAL_UINT(0,tracker.live);
}
static bool write_text(void* context, const char* text, size_t size)
{
    char* output = context;
    const size_t len = strlen(output);
    if (size >= 2048 - len) return false;
    memcpy(output + len, text, size);
    output[len + size] = '\0';
    return true;
}

static void test_sleep_and_independent_instances(void)
{
    begin(); add_scored(0,0); add_scored(1,1); finish();
    char output[2048] = {0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_text, output));
    TEST_ASSERT_NOT_NULL(strstr(output, "MemoryUtilitySelector"));
    fixture_t other = {.running=1,.success=SIZE_MAX};
    other.scores[0]=1; other.scores[1]=3;
    breeze_instance_t* second=breeze_instance_create(tree,&other);
    TEST_ASSERT_NOT_NULL(second);
    f.scores[0]=3; f.scores[1]=1; f.running=0;
    const breeze_schedule_slot_t slot={1,0};
    const uint32_t period=1;
    breeze_scheduler_t* scheduler=NULL;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_scheduler_create_dynamic(&slot,1,&period,1,NULL,&scheduler));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_enable_wake(scheduler));
    const breeze_batch_storage_t storage={instance,breeze_instance_get_storage_stride(tree),1};
    for (uint64_t frame=0;frame<5;++frame) {
        if (frame==1) {
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_set_awake(scheduler,0,false));
            f.scores[0]=0; f.scores[1]=100;
        }
        if (frame==3) TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_request(scheduler,0));
        size_t due,count;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
            breeze_scheduler_collect(scheduler,frame,&due,1,&count,BREEZE_SCHEDULE_ORDERED));
        TEST_ASSERT_EQUAL_UINT(frame==0 || frame==3 ? 1 : 0,count);
        if (count) {
            breeze_batch_result_t result;
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tick_indexed(&storage,&due,count,&result));
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,result.error);
            TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING,result.status);
        }
        breeze_status_t status;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tick(second,&status));
        TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING,status);
    }
    TEST_ASSERT_EQUAL_UINT(2,f.score_count);
    TEST_ASSERT_EQUAL_UINT(2,f.visit_count);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[0]); TEST_ASSERT_EQUAL_UINT(0,f.visited[1]);
    TEST_ASSERT_EQUAL_UINT(2,other.score_count);
    TEST_ASSERT_EQUAL_UINT(5,other.visit_count);
    for (size_t i=0;i<5;++i) TEST_ASSERT_EQUAL_UINT(1,other.visited[i]);
    breeze_scheduler_destroy(scheduler);
    breeze_instance_destroy(second);
}

static void begin_reactive(double threshold)
{
    const breeze_utility_selector_desc_t desc = {BREEZE_COMPOSITE_REACTIVE, threshold};
    TEST_ASSERT_TRUE(breeze_builder_utility_selector(builder, &desc));
}

static void test_reactive_hysteresis_and_preemption(void)
{
    begin_reactive(0.25);
    add_scored(0,0); add_scored(1,1); add_scored(2,2); finish();
    f.scores[0]=1; f.scores[1]=0.5; f.scores[2]=0.25; f.running=0;
    tick(BREEZE_RUNNING);
    f.scores[1]=1.25; /* exact binary threshold: retain */
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(0,f.aborts);
    f.scores[1]=1.5; f.running=1;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1,f.aborts);
    TEST_ASSERT_EQUAL_UINT(400,f.events[2]);
    TEST_ASSERT_EQUAL_UINT(1,f.events[3]);
    TEST_ASSERT_EQUAL_UINT(9,f.score_count);
    f.scores[1]=0; f.scores[0]=0; f.scores[2]=0;
    tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(2,f.aborts);
    TEST_ASSERT_EQUAL_UINT(3,f.visit_count);
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tree_inspect_node(tree,0,&info));
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_REACTIVE,info.config.composite_policy);
    char output[2048]={0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tree_visualize(tree,BREEZE_VISUALIZE_DOT,write_text,output));
    TEST_ASSERT_NOT_NULL(strstr(output,"ReactiveUtilitySelector"));
}

static void test_reactive_fallback_no_restart(void)
{
    begin_reactive(0);
    add_scored(0,0); add_scored(1,1); add_scored(2,2); finish();
    f.scores[0]=2; f.scores[1]=1; f.scores[2]=1; f.running=0;
    tick(BREEZE_RUNNING);
    f.scores[1]=3; f.running=SIZE_MAX; f.success=2;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1,f.aborts);
    TEST_ASSERT_EQUAL_UINT(3,f.visit_count);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[1]);
    TEST_ASSERT_EQUAL_UINT(2,f.visited[2]);
    /* A previously preempted candidate is eligible again next visit. */
    f.scores[0]=4; f.running=0; f.success=SIZE_MAX;
    tick(BREEZE_RUNNING);
    /* Equal scores retain the active child even if earlier declaration wins ties. */
    f.scores[1]=4;
    tick(BREEZE_RUNNING);
    f.running=SIZE_MAX; f.success=1;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[5]);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[6]);
    TEST_ASSERT_EQUAL_UINT(1,f.aborts);
}

static void test_reactive_invalid_before_preemption(void)
{
    begin_reactive(0); add_scored(0,0); add_scored(1,1); add_scored(2,2); finish();
    f.scores[0]=2; f.scores[1]=1; f.scores[2]=1; f.running=0;
    tick(BREEZE_RUNNING);
    f.scores[1]=DBL_MAX; f.scores[2]=NAN;
    breeze_status_t status=BREEZE_RUNNING;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_UTILITY,breeze_tick(instance,&status));
    TEST_ASSERT_EQUAL_UINT(1,f.visit_count);
    TEST_ASSERT_EQUAL_UINT(1,f.aborts); /* normal error recovery */
    TEST_ASSERT_EQUAL_UINT(6,f.score_count);
    f.scores[2]=1; f.running=1;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(1,f.visited[1]);
}

static void test_reactive_later_child_tie_and_sleep(void)
{
    begin_reactive(0); add_scored(0,0); add_scored(1,1); finish();
    f.scores[0]=1; f.scores[1]=2; f.running=1;
    tick(BREEZE_RUNNING);
    f.scores[0]=2; tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(0,f.aborts);
    const breeze_schedule_slot_t slot={1,0};
    const uint32_t period=1;
    breeze_scheduler_t* scheduler=NULL;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_create_dynamic(&slot,1,&period,1,NULL,&scheduler));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_enable_wake(scheduler));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_set_awake(scheduler,0,false));
    f.scores[0]=3; f.running=0;
    size_t due,count;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_collect(scheduler,0,&due,1,&count,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(0,count); TEST_ASSERT_EQUAL_UINT(4,f.score_count);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_request(scheduler,0));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_scheduler_collect(scheduler,5,&due,1,&count,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(1,count);
    const breeze_batch_storage_t storage={instance,breeze_instance_get_storage_stride(tree),1};
    breeze_batch_result_t result;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,breeze_tick_indexed(&storage,&due,count,&result));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,result.error);
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING,result.status);
    TEST_ASSERT_EQUAL_UINT(1,f.aborts); TEST_ASSERT_EQUAL_UINT(6,f.score_count);
    TEST_ASSERT_EQUAL_UINT(0,f.visited[2]);
    breeze_scheduler_destroy(scheduler);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_snapshot_fallback_and_ties);
    RUN_TEST(test_invalid_and_ineligible);
    RUN_TEST(test_cancel_and_inspection);
    RUN_TEST(test_owned_composition);
    RUN_TEST(test_validation);
    RUN_TEST(test_wide_heap);
    RUN_TEST(test_allocator_failures);
    RUN_TEST(test_sleep_and_independent_instances);
    RUN_TEST(test_reactive_hysteresis_and_preemption);
    RUN_TEST(test_reactive_fallback_no_restart);
    RUN_TEST(test_reactive_invalid_before_preemption);
    RUN_TEST(test_reactive_later_child_tie_and_sleep);
    return UNITY_END();
}
