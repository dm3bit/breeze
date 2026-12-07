// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_trace.h"
#include "instance.h"
#include "unity.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    void* block;
    size_t size;
    unsigned allocations;
    unsigned releases;
    bool fail;
} tracker_t;

typedef struct {
    unsigned enters;
    unsigned ticks;
    unsigned exits;
    unsigned events;
    breeze_instance_t* instance;
} workload_t;

static void* allocate(void* context, size_t size)
{
    tracker_t* t = context;
    TEST_ASSERT_NULL(t->block);
    TEST_ASSERT_TRUE(size > 0);
    ++t->allocations;
    if (t->fail) {
        return NULL;
    }
    t->block = malloc(size);
    TEST_ASSERT_NOT_NULL(t->block);
    t->size = size;
    memset(t->block, 0xa5, size);
    return t->block;
}

static void* resize(void* context, void* pointer, size_t old_size, size_t new_size)
{
    (void)context;
    (void)pointer;
    (void)old_size;
    (void)new_size;
    TEST_FAIL_MESSAGE("Instance must not resize its allocation");
    return NULL;
}

static void release(void* context, void* pointer, size_t size)
{
    tracker_t* t = context;
    TEST_ASSERT_NOT_NULL(t->block);
    TEST_ASSERT_EQUAL_PTR(t->block, pointer);
    TEST_ASSERT_TRUE(size == t->size);
    ++t->releases;
    free(pointer);
    t->block = NULL;
}

static breeze_allocator_t allocator(tracker_t* t)
{
    return (breeze_allocator_t){t, allocate, resize, release};
}

static void enter(void* context, const void* parameters, void* state)
{
    (void)parameters;
    workload_t* w = context;
    ++w->enters;
    TEST_ASSERT_TRUE((uintptr_t)state % _Alignof(max_align_t) == 0);
    *(max_align_t*)state = (max_align_t){0};
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    workload_t* w = context;
    ++w->ticks;
    return BREEZE_RUNNING;
}

static void exit_action(void* context, const void* parameters, void* state,
                        breeze_exit_reason_t reason)
{
    (void)parameters;
    (void)state;
    workload_t* w = context;
    TEST_ASSERT_EQUAL_INT(BREEZE_EXIT_ABORTED, reason);
    ++w->exits;
    /* Destruction during the cancellation callback must be ignored. */
    breeze_instance_destroy(w->instance);
}

static void trace(const breeze_instance_t* instance, const breeze_trace_event_t* event,
                  void* context)
{
    (void)instance;
    (void)event;
    workload_t* w = context;
    ++w->events;
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_tree_t* build(size_t state_size, size_t alignment)
{
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = tick, .exit = exit_action,
        .state_size = state_size, .state_alignment = alignment,
    };
    TEST_ASSERT_TRUE(breeze_builder_action(b, &desc));
    breeze_tree_t* tree = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(b);
    return tree;
}

void setUp(void) {}
void tearDown(void) {}

static void run(breeze_instance_t* instance, workload_t* w)
{
    TEST_ASSERT_NOT_NULL(instance);
    w->instance = instance;
    TEST_ASSERT_EQUAL_PTR(w, breeze_instance_get_context(instance));
    if (breeze_trace_supported()) {
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_set_trace(instance, trace, w));
    }
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_UINT(1, w->enters);
    TEST_ASSERT_EQUAL_UINT(1, w->ticks);
    TEST_ASSERT_EQUAL_UINT(0, w->exits);
}

static void test_custom_lifecycle(void)
{
    breeze_tree_t* tree = build(sizeof(max_align_t), _Alignof(max_align_t));
    tracker_t t = {0};
    breeze_allocator_t a = allocator(&t);
    workload_t w = {0};
    breeze_instance_t* instance = breeze_instance_create_with_allocator(tree, &w, &a);
    TEST_ASSERT_NOT_NULL(instance);
    TEST_ASSERT_EQUAL_UINT(1, t.allocations);
    TEST_ASSERT_TRUE(t.size >= breeze_instance_get_storage_size(tree) + sizeof(a));
    TEST_ASSERT_EQUAL_PTR(tree, breeze_instance_get_tree(instance));
    a = (breeze_allocator_t){0};
    run(instance, &w);
    TEST_ASSERT_EQUAL_UINT(1, t.allocations);
    breeze_instance_destroy(instance);
    TEST_ASSERT_EQUAL_UINT(1, w.exits);
    TEST_ASSERT_EQUAL_UINT(1, t.releases);
    TEST_ASSERT_NULL(t.block);
    if (breeze_trace_supported()) {
        TEST_ASSERT_TRUE(w.events > 0);
    }
    breeze_tree_destroy(tree);
}

static void test_external_storage(void)
{
    breeze_tree_t* tree = build(sizeof(max_align_t), _Alignof(max_align_t));
    const size_t size = breeze_instance_get_storage_size(tree);
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    TEST_ASSERT_TRUE(alignment >= _Alignof(max_align_t));
    unsigned char* storage = malloc(size + alignment);
    TEST_ASSERT_NOT_NULL(storage);
    memset(storage, 0xa5, size + alignment);
    TEST_ASSERT_NULL(breeze_instance_init(tree, NULL, storage, size - 1));
    TEST_ASSERT_NULL(breeze_instance_init(tree, NULL, storage + 1, size));
    TEST_ASSERT_NULL(breeze_instance_init(tree, NULL, NULL, size));
    TEST_ASSERT_NULL(breeze_instance_init(NULL, NULL, storage, size));
    for (size_t i = 0; i < size + alignment; ++i) {
        TEST_ASSERT_EQUAL_HEX8(0xa5, storage[i]);
    }
    for (unsigned i = 0; i < 2; ++i) {
        workload_t w = {0};
        breeze_instance_t* instance = breeze_instance_init(tree, &w, storage, size + alignment);
        TEST_ASSERT_EQUAL_PTR(storage, instance);
        if (breeze_trace_supported()) {
            breeze_status_t status;
            w.instance = instance;
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
            TEST_ASSERT_EQUAL_UINT(0, w.events); /* No stale sink after reuse. */
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_instance_abort(instance));
            w = (workload_t){0};
        }
        run(instance, &w);
        breeze_instance_destroy(instance);
        TEST_ASSERT_EQUAL_UINT(1, w.exits);
        for (size_t j = size; j < size + alignment; ++j) {
            TEST_ASSERT_EQUAL_HEX8(0xa5, storage[j]);
        }
    }
    free(storage);
    breeze_tree_destroy(tree);
}

static void test_pool_slots(void)
{
    breeze_tree_t* tree = build(sizeof(max_align_t), _Alignof(max_align_t));
    const size_t size = breeze_instance_get_storage_size(tree);
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    const size_t stride = breeze_instance_get_storage_stride(tree);
    TEST_ASSERT_TRUE(stride >= size);
    TEST_ASSERT_TRUE(stride - size < alignment);
    TEST_ASSERT_TRUE(stride % alignment == 0);
    unsigned char* pool = malloc(stride * 3);
    TEST_ASSERT_NOT_NULL(pool);
    memset(pool, 0xa5, stride * 3);
    workload_t w[3] = {{0}};
    breeze_instance_t* instances[3];
    for (size_t i = 0; i < 3; ++i) {
        instances[i] = breeze_instance_init(tree, &w[i], pool + i * stride, stride);
        run(instances[i], &w[i]);
    }
    breeze_instance_destroy(instances[1]);
    TEST_ASSERT_EQUAL_UINT(1, w[1].exits);
    TEST_ASSERT_EQUAL_UINT(0, w[0].exits);
    TEST_ASSERT_EQUAL_UINT(0, w[2].exits);
    breeze_status_t status;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instances[0], &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
    TEST_ASSERT_EQUAL_UINT(1, w[0].enters);
    TEST_ASSERT_EQUAL_UINT(2, w[0].ticks);
    TEST_ASSERT_EQUAL_UINT(1, w[2].ticks);
    breeze_instance_destroy(instances[2]);
    breeze_instance_destroy(instances[0]);
    for (size_t i = 0; i < 3; ++i) {
        TEST_ASSERT_EQUAL_UINT(1, w[i].exits);
        for (size_t j = size; j < stride; ++j) {
            TEST_ASSERT_EQUAL_HEX8(0xa5, pool[i * stride + j]);
        }
    }
    free(pool);
    breeze_tree_destroy(tree);
}

static void test_stride_rounding(void)
{
    /* Exercise several sizes, including non-aligned storage ends. */
    for (size_t extra = 0; extra <= _Alignof(max_align_t); ++extra) {
        breeze_tree_t* tree = build(sizeof(max_align_t) + extra, _Alignof(max_align_t));
        const size_t size = breeze_instance_get_storage_size(tree);
        const size_t alignment = breeze_instance_get_storage_alignment(tree);
        const size_t stride = breeze_instance_get_storage_stride(tree);
        TEST_ASSERT_TRUE(size > 0);
        TEST_ASSERT_TRUE(alignment > 0);
        TEST_ASSERT_TRUE(stride == size + (alignment - size % alignment) % alignment);
        breeze_tree_destroy(tree);
    }
}

static void test_stateless_and_invalid(void)
{
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE(breeze_builder_condition(b, condition, NULL));
    breeze_tree_t* tree = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(b);
    tracker_t t = {0};
    breeze_allocator_t a = allocator(&t);
    TEST_ASSERT_EQUAL_UINT(0, breeze_instance_get_storage_size(NULL));
    TEST_ASSERT_EQUAL_UINT(0, breeze_instance_get_storage_alignment(NULL));
    TEST_ASSERT_TRUE(breeze_instance_get_storage_stride(NULL) == 0);
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(NULL, NULL, &a));
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, NULL, NULL));
    breeze_allocator_t invalid = a;
    invalid.reallocate = NULL;
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, NULL, &invalid));
    TEST_ASSERT_EQUAL_UINT(0, t.allocations);
    t.fail = true;
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, NULL, &a));
    TEST_ASSERT_EQUAL_UINT(1, t.allocations);
    TEST_ASSERT_EQUAL_UINT(0, t.releases);
    t.fail = false;
    const size_t size = breeze_instance_get_storage_size(tree);
    TEST_ASSERT_TRUE(size == sizeof(breeze_instance_t));
    TEST_ASSERT_TRUE(breeze_instance_get_storage_stride(tree) == size);
    breeze_instance_t* instances[3] = {
        breeze_instance_create(tree, NULL),
        breeze_instance_create_with_allocator(tree, NULL, &a),
        NULL,
    };
    void* storage = malloc(size);
    TEST_ASSERT_NOT_NULL(storage);
    instances[2] = breeze_instance_init(tree, NULL, storage, size);
    for (size_t i = 0; i < 3; ++i) {
        TEST_ASSERT_NOT_NULL(instances[i]);
        breeze_status_t status;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instances[i], &status));
        TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
        breeze_instance_destroy(instances[i]);
    }
    TEST_ASSERT_EQUAL_UINT(2, t.allocations);
    TEST_ASSERT_EQUAL_UINT(1, t.releases);
    free(storage);
    breeze_tree_destroy(tree);
}

static void test_size_overflow(void)
{
    tracker_t t = {0};
    breeze_allocator_t a = allocator(&t);
    breeze_tree_t* tree = build(SIZE_MAX - sizeof(breeze_action_state_t) - 1, 1);
    TEST_ASSERT_EQUAL_UINT(0, breeze_instance_get_storage_size(tree));
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, NULL, &a));
    TEST_ASSERT_EQUAL_UINT(0, t.allocations);
    breeze_tree_destroy(tree);
    /* Ordinary layout fits, but adding the custom prefix overflows. */
    tree = build(SIZE_MAX - sizeof(breeze_instance_t) - sizeof(breeze_action_state_t), 1);
    TEST_ASSERT_TRUE(breeze_instance_get_storage_size(tree) == SIZE_MAX);
    TEST_ASSERT_TRUE(breeze_instance_get_storage_stride(tree) == 0);
    TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, NULL, &a));
    TEST_ASSERT_EQUAL_UINT(0, t.allocations);
    breeze_tree_destroy(tree);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_custom_lifecycle);
    RUN_TEST(test_external_storage);
    RUN_TEST(test_pool_slots);
    RUN_TEST(test_stride_rounding);
    RUN_TEST(test_stateless_and_invalid);
    RUN_TEST(test_size_overflow);
    return UNITY_END();
}
