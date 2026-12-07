// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_inspect.h"
#include "breeze_visualize.h"
#include "tree.h"
#include "unity.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t draws[16];
    size_t used, count, visited;
    size_t visits[400];
    uint32_t rng;
    bool running, succeed;
    unsigned aborts;
} fixture_t;
static fixture_t f;
static breeze_builder_t* builder;
static breeze_tree_t *tree, *composed;
static breeze_instance_t* instance;
static size_t ids[400];

static uint32_t draw(void* context, const void* parameters)
{
    (void)parameters;
    fixture_t* c = context;
    TEST_ASSERT_TRUE(c->used < c->count);
    return c->draws[c->used++];
}
static uint32_t prng(void* context, const void* parameters)
{
    (void)parameters;
    fixture_t* c = context;
    uint32_t x = c->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return c->rng = x;
}
static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)state;
    fixture_t* c = context;
    const size_t id = *(const size_t*)parameters;
    TEST_ASSERT_TRUE(c->visited < 400);
    c->visits[c->visited++] = id;
    if (id == 1 && c->running) return BREEZE_RUNNING;
    return c->succeed ? BREEZE_SUCCESS : BREEZE_FAILURE;
}
static void leave(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)parameters; (void)state;
    if (reason == BREEZE_EXIT_ABORTED) ++((fixture_t*)context)->aborts;
}
static void add(size_t id)
{
    const breeze_action_desc_t desc = {.tick=action,.exit=leave,.parameters=&ids[id]};
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &desc));
}
static void begin(breeze_random_fn rng)
{
    const breeze_random_selector_desc_t desc = {rng, NULL};
    TEST_ASSERT_TRUE(breeze_builder_weighted_selector(builder, &desc));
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
    breeze_status_t result;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &result));
    TEST_ASSERT_EQUAL_INT(expected, result);
}
static double weight(const breeze_tree_t* t, size_t root, size_t ordinal)
{
    double value;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_inspect_child_weight(t, root, ordinal, &value));
    return value;
}
void setUp(void)
{
    f = (fixture_t){0};
    builder = breeze_builder_create();
    tree = composed = NULL; instance = NULL;
    TEST_ASSERT_NOT_NULL(builder);
    for (size_t i = 0; i < 400; ++i) ids[i] = i;
}
void tearDown(void)
{
    breeze_instance_destroy(instance);
    breeze_tree_destroy(composed);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}
static void test_running_fallback_and_zero(void)
{
    begin(draw);
    add(0); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 0));
    add(1); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 60));
    add(2); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 2, 30));
    add(3); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 3, 10));
    finish();
    f.count = 4; f.running = true;
    tick(BREEZE_RUNNING); tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, f.used);
    TEST_ASSERT_EQUAL_UINT(1, f.visits[0]);
    TEST_ASSERT_EQUAL_UINT(1, f.visits[1]);
    f.running = false;
    tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(4, f.used);
    TEST_ASSERT_EQUAL_UINT(5, f.visited);
    TEST_ASSERT_EQUAL_UINT(1, f.visits[2]);
    TEST_ASSERT_EQUAL_UINT(3, f.visits[3]); /* swap-removal order */
    TEST_ASSERT_EQUAL_UINT(2, f.visits[4]);
    f.used = 0; f.running = true;
    tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
    TEST_ASSERT_EQUAL_UINT(1, f.aborts);
    f.used = 0; tick(BREEZE_RUNNING);
    TEST_ASSERT_EQUAL_UINT(2, f.used);
}
static void test_extreme_weights(void)
{
    begin(draw);
    add(0); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, DBL_MAX));
    add(1); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, DBL_MAX));
    add(2); TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 2, DBL_MIN));
    finish();
    f.count = 4; f.draws[0] = UINT32_MAX; f.draws[1] = UINT32_MAX;
    tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(1, f.visits[0]);
    TEST_ASSERT_EQUAL_UINT(0, f.visits[1]);
    TEST_ASSERT_EQUAL_UINT(2, f.visits[2]);
    TEST_ASSERT_EQUAL_UINT(4, f.used);
}
static void test_zero_and_single(void)
{
    begin(draw); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 0));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 0));
    finish(); tick(BREEZE_FAILURE);
    TEST_ASSERT_EQUAL_UINT(0, f.visited);
    breeze_instance_destroy(instance); instance = NULL;
    breeze_tree_destroy(tree); tree = NULL;
    breeze_builder_reset(builder);
    begin(draw); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 0));
    finish(); f.succeed = true; tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(1, f.visits[0]);
    TEST_ASSERT_EQUAL_UINT(0, f.used);
}
static void test_composition_and_defaults(void)
{
    begin(draw);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    add(0); add(1); TEST_ASSERT_TRUE(breeze_builder_end(builder));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 0));
    add(2); add(3);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 2, 7));
    finish();
    TEST_ASSERT_TRUE(weight(tree, 0, 0) == 0);
    TEST_ASSERT_TRUE(weight(tree, 0, 1) == 1);
    TEST_ASSERT_TRUE(weight(tree, 0, 2) == 7);
    breeze_instance_destroy(instance); instance = NULL;
    breeze_builder_reset(builder);
    begin(draw); TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, tree));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 3));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    composed = breeze_builder_build(builder); TEST_ASSERT_NOT_NULL(composed);
    breeze_tree_destroy(tree); tree = NULL;
    TEST_ASSERT_TRUE(weight(composed, 0, 0) == 3);
    TEST_ASSERT_TRUE(weight(composed, 1, 0) == 0);
    TEST_ASSERT_TRUE(weight(composed, 1, 1) == 1);
    TEST_ASSERT_TRUE(weight(composed, 1, 2) == 7);
    double unchanged = 123;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT,
        breeze_tree_inspect_child_weight(composed, 1, 3, &unchanged));
    TEST_ASSERT_TRUE(unchanged == 123);
    instance = breeze_instance_create(composed, &f); TEST_ASSERT_NOT_NULL(instance);
    f.succeed = true; f.count = 2; tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(2, f.visits[0]);
}
static void test_validation(void)
{
    const double bad[] = {-1, NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < sizeof(bad)/sizeof(*bad); ++i) {
        breeze_builder_reset(builder); begin(draw); add(0);
        TEST_ASSERT_FALSE(breeze_builder_set_child_weight(builder, 0, bad[i]));
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
        TEST_ASSERT_NULL(breeze_builder_build(builder));
    }
    breeze_builder_reset(builder); begin(draw);
    TEST_ASSERT_FALSE(breeze_builder_set_child_weight(builder, 0, 1));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY)); add(0);
    TEST_ASSERT_FALSE(breeze_builder_set_child_weight(builder, 0, 1));
}
static void test_distribution(void)
{
    begin(prng); add(0); add(1); add(2); add(3);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 0, 60));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 25));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 2, 15));
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 3, 0));
    finish(); f.rng = 123456789; f.succeed = true;
    unsigned counts[4] = {0};
    for (size_t i = 0; i < 30000; ++i) {
        f.visited = 0; tick(BREEZE_SUCCESS);
        ++counts[f.visits[0]];
    }
    TEST_ASSERT_TRUE(counts[0] > 17400 && counts[0] < 18600);
    TEST_ASSERT_TRUE(counts[1] > 6900 && counts[1] < 8100);
    TEST_ASSERT_TRUE(counts[2] > 3900 && counts[2] < 5100);
    TEST_ASSERT_EQUAL_UINT(0, counts[3]);
}
static bool write_text(void* context, const char* text, size_t size)
{
    char* output = context;
    const size_t len = strlen(output);
    if (len + size >= 2048) return false;
    memcpy(output + len, text, size); output[len + size] = '\0'; return true;
}
static void test_visualization_and_layout(void)
{
    begin(draw); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 7)); finish();
    char output[2048] = {0};
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
        breeze_tree_visualize(tree, BREEZE_VISUALIZE_DOT, write_text, output));
    TEST_ASSERT_NOT_NULL(strstr(output, "WeightedRandomSelector"));
    TEST_ASSERT_NOT_NULL(strstr(output, "weight=7"));
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(tree, 0, &info));
    TEST_ASSERT_EQUAL_INT(BREEZE_INSPECT_WEIGHTED_SELECTOR, info.kind);
    breeze_builder_reset(builder);
    const breeze_random_selector_desc_t desc = {draw, NULL};
    TEST_ASSERT_TRUE(breeze_builder_random_selector(builder, &desc)); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    composed = breeze_builder_build(builder); TEST_ASSERT_NOT_NULL(composed);
    TEST_ASSERT_EQUAL_UINT(breeze_instance_get_storage_stride(composed),
        breeze_instance_get_storage_stride(tree));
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

static void test_allocator_failures(void)
{
    tracker_t tracker = {0};
    const breeze_allocator_t allocator = {&tracker, allocate, resize, release};
    breeze_builder_destroy(builder);
    builder = breeze_builder_create_with_allocator(&allocator);
    TEST_ASSERT_NOT_NULL(builder);
    begin(draw); add(0); add(1);
    tracker.fail_at = tracker.calls + 1;
    TEST_ASSERT_FALSE(breeze_builder_set_child_weight(builder, 1, 2));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
    breeze_builder_destroy(builder); builder = NULL;
    TEST_ASSERT_EQUAL_UINT(0, tracker.live);
    builder = breeze_builder_create();
    begin(draw); add(0); add(1);
    TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 2));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    tracker = (tracker_t){0};
    tree = breeze_builder_build_with_allocator(builder, &allocator);
    TEST_ASSERT_NOT_NULL(tree);
    const size_t calls = tracker.calls;
    breeze_tree_destroy(tree); tree = NULL;
    TEST_ASSERT_EQUAL_UINT(0, tracker.live);
    for (size_t fail = 1; fail <= calls; ++fail) {
        tracker = (tracker_t){.fail_at=fail};
        tree = breeze_builder_build_with_allocator(builder, &allocator);
        TEST_ASSERT_NULL(tree);
        TEST_ASSERT_EQUAL_UINT(0, tracker.live);
        breeze_builder_reset(builder);
        begin(draw); add(0); add(1);
        TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, 1, 2));
        TEST_ASSERT_TRUE(breeze_builder_end(builder));
    }
    tracker = (tracker_t){0};
    tree = breeze_builder_build_with_allocator(builder, &allocator);
    TEST_ASSERT_NOT_NULL(tree);
    instance = breeze_instance_create_with_allocator(tree, &f, &allocator);
    TEST_ASSERT_NOT_NULL(instance);
    const size_t before = tracker.calls;
    f.count = 2; f.succeed = true;
    tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(before, tracker.calls);
    breeze_instance_destroy(instance); instance = NULL;
    breeze_tree_destroy(tree); tree = NULL;
    TEST_ASSERT_EQUAL_UINT(0, tracker.live);
}

static void test_wide_children_and_builder_growth(void)
{
    begin(draw);
    for (size_t i = 0; i < 301; ++i) {
        add(i);
        TEST_ASSERT_TRUE(breeze_builder_set_child_weight(builder, i, i == 300 ? 4 : 0));
    }
    finish();
    TEST_ASSERT_TRUE(weight(tree, 0, 300) == 4);
    TEST_ASSERT_TRUE(weight(tree, 0, 0) == 0);
    f.succeed = true; tick(BREEZE_SUCCESS);
    TEST_ASSERT_EQUAL_UINT(300, f.visits[0]);
    TEST_ASSERT_EQUAL_UINT(0, f.used);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_running_fallback_and_zero);
    RUN_TEST(test_extreme_weights);
    RUN_TEST(test_zero_and_single);
    RUN_TEST(test_composition_and_defaults);
    RUN_TEST(test_validation);
    RUN_TEST(test_distribution);
    RUN_TEST(test_visualization_and_layout);
    RUN_TEST(test_allocator_failures);
    RUN_TEST(test_wide_children_and_builder_growth);
    return UNITY_END();
}
