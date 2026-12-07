// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_inspect.h"
#include "breeze_visualize.h"
#include "breeze_trace.h"
#include "unity.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t draws[16];
    size_t draw_count, draws_used;
    size_t visits[512], visited;
    unsigned enters, exits, aborts;
    bool running, invalid, gate;
} fixture_t;

static fixture_t f, other;
static breeze_builder_t* builder;
static breeze_tree_t *tree, *composed;
static breeze_instance_t *instance, *second;
static size_t ids[400];
static const uint32_t rng_tag = 123;

static uint32_t random_draw(void* context, const void* parameters)
{
    fixture_t* c = context;
    TEST_ASSERT_EQUAL_PTR(&rng_tag, parameters);
    TEST_ASSERT_TRUE(c->draws_used < c->draw_count);
    return c->draws[c->draws_used++];
}

static const breeze_random_selector_desc_t random_desc = {random_draw, &rng_tag};

static void enter(void* context, const void* parameters, void* state)
{
    (void)parameters; (void)state;
    ++((fixture_t*)context)->enters;
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)state;
    fixture_t* c = context;
    size_t id = *(const size_t*)parameters;
    TEST_ASSERT_TRUE(c->visited < 512);
    c->visits[c->visited++] = id;
    if (c->invalid) return (breeze_status_t)99;
    if (id == 1 && c->running) return BREEZE_RUNNING;
    return id == 2 ? BREEZE_SUCCESS : BREEZE_FAILURE;
}

static void leave(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)parameters; (void)state;
    fixture_t* c = context;
    ++c->exits;
    if (reason == BREEZE_EXIT_ABORTED) ++c->aborts;
}

static bool fail_condition(void* context, const void* parameters)
{
    fixture_t* c = context;
    TEST_ASSERT_TRUE(c->visited < 512);
    c->visits[c->visited++] = *(const size_t*)parameters;
    return false;
}

void setUp(void)
{
    f = (fixture_t){0}; other = f;
    tree = composed = NULL; instance = second = NULL;
    builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    for (size_t i = 0; i < 400; ++i) ids[i] = i;
}

void tearDown(void)
{
    breeze_instance_destroy(second);
    breeze_instance_destroy(instance);
    breeze_tree_destroy(composed);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

static void add_action(size_t id)
{
    const breeze_action_desc_t desc = {.enter=enter,.tick=action,.exit=leave,.parameters=&ids[id]};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}

static void build_three(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    add_action(0); add_action(1); add_action(2);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
}

static void expect_tick(breeze_instance_t* inst, breeze_status_t expected)
{
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(inst, &status));
    TEST_ASSERT_EQUAL_INT(expected, status);
}

static size_t selected(breeze_instance_t* inst, size_t index)
{
    breeze_node_state_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_inspect_node(inst, index, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_STATE_COMPOSITE, info.kind);
    return info.state.running_child;
}

static void test_running_fallback_and_rejection(void)
{
    build_three();
    f.draws[0] = UINT32_MAX; /* rejected for bound 3 */
    f.draws[1] = 0; /* A fails */
    f.draws[2] = 1; /* B runs; C is sole remainder */
    f.draws[3] = 2; /* new activation chooses C */
    f.draw_count = 4; f.running = true;
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, f.draws_used);
    TEST_ASSERT_EQUAL_UINT(2, selected(instance, 0));
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, f.draws_used);
    f.running = false;
    expect_tick(instance, BREEZE_SUCCESS);
    const size_t expected[] = {0,1,1,1,2};
    TEST_ASSERT_EQUAL_UINT(5, f.visited);
    for (size_t i = 0; i < 5; ++i) TEST_ASSERT_EQUAL_UINT(expected[i], f.visits[i]);
    TEST_ASSERT_EQUAL_UINT(3, f.enters);
    TEST_ASSERT_EQUAL_UINT(3, f.exits);
    TEST_ASSERT_EQUAL_UINT(0, f.aborts);
    TEST_ASSERT_TRUE(selected(instance, 0) == SIZE_MAX);
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(4, f.draws_used);
    TEST_ASSERT_EQUAL_UINT(2, f.visits[5]);
}

static void test_abort_error_and_independent_instances(void)
{
    build_three();
    f.draws[0] = f.draws[1] = 1; f.draws[2] = 2; f.draw_count = 3;
    f.running = true;
    other.draws[0] = 2; other.draw_count = 1;
    second = breeze_instance_create(tree, &other);
    TEST_ASSERT_NOT_NULL(second);
    expect_tick(instance, BREEZE_RUNNING);
    expect_tick(second, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, selected(instance, 0));
    TEST_ASSERT_TRUE(selected(second, 0) == SIZE_MAX);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1, f.aborts);
    TEST_ASSERT_TRUE(selected(instance, 0) == SIZE_MAX);
    f.invalid = true;
    breeze_status_t status = BREEZE_SUCCESS;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STATUS, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    TEST_ASSERT_EQUAL_UINT(2, f.aborts);
    TEST_ASSERT_TRUE(selected(instance, 0) == SIZE_MAX);
    f.invalid = false;
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(3, f.draws_used);
}

static void test_exhaustion_and_single(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    for (size_t i = 0; i < 4; ++i) TEST_ASSERT_TRUE(breeze_builder_condition(builder, fail_condition, &ids[i]));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
    f.draw_count = 6;
    expect_tick(instance, BREEZE_FAILURE);
    expect_tick(instance, BREEZE_FAILURE);
    const size_t expected[] = {0,3,2,1};
    for (size_t i = 0; i < 8; ++i) TEST_ASSERT_EQUAL_UINT(expected[i%4], f.visits[i]);
    TEST_ASSERT_EQUAL_UINT(6, f.draws_used);
    breeze_instance_destroy(instance); instance = NULL;
    breeze_tree_destroy(tree); tree = NULL;
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    add_action(2);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(6, f.draws_used);
}

static bool write_text(void* context, const char* data, size_t size)
{
    char* out = context;
    size_t used = strlen(out);
    if (size >= 2048 - used) return false;
    memcpy(out + used, data, size); out[used + size] = '\0';
    return true;
}

static void test_composition_and_wide_child(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    for (size_t i = 0; i < 300; ++i) TEST_ASSERT_TRUE(breeze_builder_condition(builder, fail_condition, &ids[i]));
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    add_action(1);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_inverter(builder));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, tree));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    composed = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(composed);
    breeze_tree_destroy(tree); tree = NULL;
    instance = breeze_instance_create(composed, &f);
    TEST_ASSERT_NOT_NULL(instance);
    f.draws[0] = 300; f.draw_count = 1; f.running = true;
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(302, selected(instance, 1));
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(composed, 1, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_RANDOM_SELECTOR, info.kind);
    TEST_ASSERT_EQUAL_INT(BREEZE_COMPOSITE_MEMORY, info.config.composite_policy);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1, f.aborts);
}

static void test_visualization_and_validation(void)
{
    build_three();
    char output[2048] = {0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_text, output));
    TEST_ASSERT_NOT_NULL(strstr(output, "RandomSelector"));
    breeze_builder_reset(builder);
    TEST_ASSERT_FALSE(breeze_builder_random_selector(builder, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    const breeze_random_selector_desc_t invalid = {0};
    TEST_ASSERT_FALSE(breeze_builder_random_selector(builder, &invalid));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_STRUCTURE, breeze_builder_get_error(builder));
}

static bool gate(void* context, const void* parameters)
{
    (void)parameters;
    return ((fixture_t*)context)->gate;
}

static void test_reactive_parent_preemption(void)
{
    TEST_ASSERT_TRUE(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, gate, NULL));
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    add_action(1); add_action(2);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create(tree, &f);
    TEST_ASSERT_NOT_NULL(instance);
    f.draws[1] = 1; f.draw_count = 2; f.running = true;
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(3, selected(instance, 2));
    f.gate = true;
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, f.aborts);
    TEST_ASSERT_TRUE(selected(instance, 2) == SIZE_MAX);
    f.gate = false;
    expect_tick(instance, BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, f.draws_used);
}

static void trace_visit(const breeze_instance_t* inst, const breeze_trace_event_t* event, void* context)
{
    (void)inst;
    if (event->kind == BREEZE_TRACE_NODE_ENTER && event->index == 0) ++*(size_t*)context;
}

static void test_sleep_resume_and_trace(void)
{
    build_three();
    size_t root_visits = 0;
    if (breeze_trace_supported()) {
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_set_trace(instance, trace_visit, &root_visits));
    }
    const breeze_schedule_slot_t slot = {1, 0};
    const uint32_t period = 1;
    breeze_scheduler_t* scheduler = NULL;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_create_dynamic(&slot, 1, &period, 1, NULL, &scheduler));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_enable_wake(scheduler));
    const breeze_batch_storage_t storage = {instance, breeze_instance_get_storage_stride(tree), 1};
    f.draws[0] = 1; f.draw_count = 1; f.running = true;
    for (uint64_t frame = 0; frame < 5; ++frame) {
        if (frame == 1) TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_set_awake(scheduler, 0, false));
        if (frame == 3) TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_request(scheduler, 0));
        size_t due, count;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_scheduler_collect(scheduler, frame, &due, 1, &count, BREEZE_SCHEDULE_ORDERED));
        TEST_ASSERT_EQUAL_UINT(frame == 0 || frame == 3 ? 1 : 0, count);
        if (count) {
            breeze_batch_result_t result;
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick_indexed(&storage, &due, count, &result));
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, result.error);
            TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, result.status);
        }
        TEST_ASSERT_EQUAL_UINT(2, selected(instance, 0));
    }
    breeze_scheduler_destroy(scheduler);
    TEST_ASSERT_EQUAL_UINT(1, f.draws_used);
    TEST_ASSERT_EQUAL_UINT(1, f.enters);
    TEST_ASSERT_EQUAL_UINT(2, f.visited);
    TEST_ASSERT_EQUAL_UINT(breeze_trace_supported() ? 2 : 0, root_visits);
    if (breeze_trace_supported()) TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_set_trace(instance, NULL, NULL));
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

static void test_allocator_and_failure_recovery(void)
{
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
    add_action(1);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, fail_condition, &ids[0]));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tracker_t tracker = {0};
    const breeze_allocator_t allocator = {&tracker, allocate, resize, release};
    tree = breeze_builder_build_with_allocator(builder, &allocator);
    TEST_ASSERT_NOT_NULL(tree);
    const size_t tree_calls = tracker.calls;
    breeze_tree_destroy(tree); tree = NULL;
    TEST_ASSERT_EQUAL_UINT(0, tracker.live);
    for (size_t fail = 1; fail <= tree_calls; ++fail) {
        tracker = (tracker_t){.fail_at=fail};
        tree = breeze_builder_build_with_allocator(builder, &allocator);
        TEST_ASSERT_NULL(tree);
        TEST_ASSERT_EQUAL_UINT(0, tracker.live);
        /* A build error is sticky; reconstruct the small builder. */
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &random_desc));
        add_action(1);
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, fail_condition, &ids[0]));
        TEST_ASSERT_TRUE(breeze_builder_end(builder));
    }
    tracker = (tracker_t){0};
    tree = breeze_builder_build_with_allocator(builder, &allocator);
    TEST_ASSERT_NOT_NULL(tree);
    const size_t live = tracker.live;
    tracker.fail_at = tracker.calls + 1;
    instance = breeze_instance_create_with_allocator(tree, &f, &allocator);
    TEST_ASSERT_NULL(instance);
    TEST_ASSERT_EQUAL_UINT(live, tracker.live);
    tracker.fail_at = 0;
    instance = breeze_instance_create_with_allocator(tree, &f, &allocator);
    TEST_ASSERT_NOT_NULL(instance);
    const size_t calls = tracker.calls;
    f.draw_count = 1; f.running = true;
    expect_tick(instance, BREEZE_RUNNING);
    expect_tick(instance, BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(calls, tracker.calls);
    breeze_instance_destroy(instance); instance = NULL;
    breeze_tree_destroy(tree); tree = NULL;
    TEST_ASSERT_EQUAL_UINT(0, tracker.live);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_running_fallback_and_rejection);
    RUN_TEST(test_abort_error_and_independent_instances);
    RUN_TEST(test_exhaustion_and_single);
    RUN_TEST(test_composition_and_wide_child);
    RUN_TEST(test_visualization_and_validation);
    RUN_TEST(test_allocator_and_failure_recovery);
    RUN_TEST(test_reactive_parent_preemption);
    RUN_TEST(test_sleep_resume_and_trace);
    return UNITY_END();
}
