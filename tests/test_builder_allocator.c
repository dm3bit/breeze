// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "breeze_inspect.h"
#include "breeze_trace.h"
#include "tree.h"
#include "unity.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define TRACK_CAPACITY 512u

typedef struct {
    void* pointer;
    size_t size;
} allocation_t;

typedef struct {
    allocation_t blocks[TRACK_CAPACITY];
    size_t count;
    size_t bytes;
    size_t calls;
    size_t resizes;
    size_t fail_at;
    void (*before_release)(void*);
    void* release_context;
} tracker_t;

static bool should_fail(tracker_t* tracker)
{
    return ++tracker->calls == tracker->fail_at;
}

static size_t find_block(const tracker_t* tracker, const void* pointer, size_t size)
{
    TEST_ASSERT_NOT_NULL(pointer);
    TEST_ASSERT_TRUE(size != 0);
    for (size_t i = 0; i < tracker->count; ++i) {
        if (tracker->blocks[i].pointer == pointer) {
            TEST_ASSERT_TRUE(tracker->blocks[i].size == size);
            return i;
        }
    }
    TEST_FAIL_MESSAGE("Foreign or already released allocation");
    return 0;
}

static void* tracked_allocate(void* context, size_t size)
{
    tracker_t* tracker = context;
    TEST_ASSERT_TRUE(size != 0);
    if (should_fail(tracker)) {
        return NULL;
    }
    TEST_ASSERT_TRUE(tracker->count < TRACK_CAPACITY);
    void* pointer = malloc(size);
    TEST_ASSERT_NOT_NULL(pointer);
    memset(pointer, 0xa5, size);
    tracker->blocks[tracker->count++] = (allocation_t){pointer, size};
    tracker->bytes += size;
    return pointer;
}

/* Force a move on every successful resize to exercise pointer updates. */
static void* tracked_resize(void* context, void* pointer, size_t old_size, size_t new_size)
{
    tracker_t* tracker = context;
    const size_t index = find_block(tracker, pointer, old_size);
    TEST_ASSERT_TRUE(new_size != 0);
    ++tracker->resizes;
    if (should_fail(tracker)) {
        return NULL;
    }
    void* moved = malloc(new_size);
    TEST_ASSERT_NOT_NULL(moved);
    memset(moved, 0xa5, new_size);
    memcpy(moved, pointer, old_size < new_size ? old_size : new_size);
    memset(pointer, 0xdd, old_size);
    free(pointer);
    tracker->blocks[index] = (allocation_t){moved, new_size};
    tracker->bytes = tracker->bytes - old_size + new_size;
    return moved;
}

static void tracked_deallocate(void* context, void* pointer, size_t size)
{
    tracker_t* tracker = context;
    const size_t index = find_block(tracker, pointer, size);
    if (tracker->before_release) {
        tracker->before_release(tracker->release_context);
    }
    memset(pointer, 0xdd, size);
    free(pointer);
    tracker->blocks[index] = tracker->blocks[--tracker->count];
    tracker->bytes -= size;
}

static breeze_allocator_t descriptor(tracker_t* tracker)
{
    return (breeze_allocator_t){tracker, tracked_allocate, tracked_resize, tracked_deallocate};
}

static void empty(const tracker_t* tracker)
{
    TEST_ASSERT_TRUE(tracker->count == 0);
    TEST_ASSERT_TRUE(tracker->bytes == 0);
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}

static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)state;
    return *(const bool*)parameters ? BREEZE_SUCCESS : BREEZE_FAILURE;
}

static const bool borrowed = true;

/* Force growth of both vectors, exercise copied and borrowed leaves,
 * replacement/clearing of names, and a mixed stateful index. */
static bool populate(breeze_builder_t* builder)
{
    const bool owned = true;
    const breeze_action_desc_t desc = {.tick = action, .parameters = &owned};
    if (!breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY) ||
        !breeze_builder_set_node_name(builder, "Root")) {
        return false;
    }
    for (size_t i = 0; i < 20; ++i) {
        if (!breeze_builder_condition_copy(builder, condition, &owned, sizeof(owned)) ||
            !breeze_builder_set_node_name(builder, "Condition") ||
            !breeze_builder_set_node_name(builder, "Replaced") ||
            !breeze_builder_set_node_id(builder, i + 1u) ||
            !breeze_builder_action_copy(builder, &desc, sizeof(owned)) ||
            !breeze_builder_set_node_name(builder, "Action") ||
            !breeze_builder_condition(builder, condition, &borrowed) ||
            !breeze_builder_set_node_name(builder, "Removed") ||
            !breeze_builder_set_node_name(builder, NULL) ||
            !breeze_builder_set_node_id(builder, i + 1u)) {
            return false;
        }
    }
    return breeze_builder_end(builder);
}

static void execute(const breeze_tree_t* tree)
{
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    breeze_instance_destroy(instance);
}

void setUp(void) {}
void tearDown(void) {}

static void test_independent_domains(void)
{
    tracker_t temporary = {0}, persistent = {0}, other = {0};
    breeze_allocator_t a = descriptor(&temporary);
    breeze_allocator_t b = descriptor(&persistent);
    breeze_builder_t* builder = breeze_builder_create_with_allocator(&a);
    TEST_ASSERT_NOT_NULL(builder);
    a = (breeze_allocator_t){0}; /* Descriptor must have been copied. */
    TEST_ASSERT_TRUE(populate(builder));
    TEST_ASSERT_TRUE(temporary.resizes > 0);
    const size_t builder_calls = temporary.calls;
    breeze_tree_t* first = breeze_builder_build_with_allocator(builder, &b);
    TEST_ASSERT_NOT_NULL(first);
    TEST_ASSERT_TRUE(temporary.calls == builder_calls);
    TEST_ASSERT_TRUE(persistent.count == 5);
    TEST_ASSERT_TRUE(persistent.resizes == 0);
    TEST_ASSERT_TRUE(persistent.bytes == sizeof(*first) +
        first->node_count * sizeof(*first->nodes) +
        first->stateful_node_count * sizeof(*first->stateful_nodes) +
        first->owned_parameters_size + first->metadata->size);
    b = descriptor(&other);
    breeze_tree_t* second = breeze_builder_build_with_allocator(builder, &b);
    TEST_ASSERT_NOT_NULL(second);
    b = (breeze_allocator_t){0};
    breeze_tree_t* standard = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(standard);
    TEST_ASSERT_TRUE(persistent.count == 5 && other.count == 5);
    breeze_builder_reset(builder);
    /* Reset retains object and both vector capacities. */
    TEST_ASSERT_TRUE(temporary.count == 3);
    breeze_builder_destroy(builder);
    empty(&temporary);
    execute(first);
    execute(second);
    execute(standard);
    TEST_ASSERT_TRUE(persistent.calls == 5 && other.calls == 5);
    breeze_tree_destroy(first);
    empty(&persistent);
    execute(second);
    breeze_tree_destroy(second);
    empty(&other);
    breeze_tree_destroy(standard);
}

static void test_cross_domain_composition(void)
{
    tracker_t source_storage = {0}, temporary = {0}, destination_storage = {0};
    const breeze_allocator_t source_alloc = descriptor(&source_storage);
    const breeze_allocator_t builder_alloc = descriptor(&temporary);
    const breeze_allocator_t dest_alloc = descriptor(&destination_storage);
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(populate(builder));
    breeze_tree_t* source = breeze_builder_build_with_allocator(builder, &source_alloc);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_destroy(builder);
    builder = breeze_builder_create_with_allocator(&builder_alloc);
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_destroy(source);
    empty(&source_storage);
    breeze_tree_t* result = breeze_builder_build_with_allocator(builder, &dest_alloc);
    TEST_ASSERT_NOT_NULL(result);
    breeze_builder_destroy(builder);
    empty(&temporary);
    TEST_ASSERT_TRUE(breeze_tree_get_node_count(result) == 123);
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(result, 2, &info));
    TEST_ASSERT_EQUAL_STRING("Replaced", info.name);
    TEST_ASSERT_TRUE(info.id == 1);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(result, 63, &info));
    TEST_ASSERT_EQUAL_STRING("Replaced", info.name);
    TEST_ASSERT_TRUE(info.id == 1);
    const size_t calls = destination_storage.calls;
    execute(result);
    TEST_ASSERT_TRUE(destination_storage.calls == calls);
    breeze_tree_destroy(result);
    empty(&destination_storage);
}

static void test_invalid_descriptors(void)
{
    tracker_t tracker = {0};
    breeze_allocator_t allocator = descriptor(&tracker);
    allocator.reallocate = NULL;
    TEST_ASSERT_NULL(breeze_builder_create_with_allocator(NULL));
    TEST_ASSERT_NULL(breeze_builder_create_with_allocator(&allocator));
    TEST_ASSERT_TRUE(tracker.calls == 0);
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &borrowed));
    TEST_ASSERT_NULL(breeze_builder_build_with_allocator(builder, NULL));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &borrowed));
    TEST_ASSERT_NULL(breeze_builder_build_with_allocator(builder, &allocator));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_INVALID_ARGUMENT, breeze_builder_get_error(builder));
    TEST_ASSERT_TRUE(tracker.calls == 0);
    breeze_builder_destroy(builder);
}

static void test_custom_builder_failures(void)
{
    tracker_t tracker = {0};
    const breeze_allocator_t allocator = descriptor(&tracker);
    breeze_builder_t* builder = breeze_builder_create_with_allocator(&allocator);
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(populate(builder));
    const size_t count = tracker.calls;
    breeze_builder_destroy(builder);
    empty(&tracker);
    for (size_t i = 1; i <= count; ++i) {
        tracker = (tracker_t){.fail_at = i};
        builder = breeze_builder_create_with_allocator(&allocator);
        if (i == 1) {
            TEST_ASSERT_NULL(builder);
        } else {
            TEST_ASSERT_NOT_NULL(builder);
            TEST_ASSERT_FALSE(populate(builder));
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
            TEST_ASSERT_NULL(breeze_builder_build(builder));
            /* Exercise reset/reuse as well as destruction of partial builders. */
            if (i % 2u == 0) {
                tracker.fail_at = 0;
                breeze_builder_reset(builder);
                TEST_ASSERT_TRUE(populate(builder));
                breeze_tree_t* tree = breeze_builder_build(builder);
                TEST_ASSERT_NOT_NULL(tree);
                execute(tree);
                breeze_tree_destroy(tree);
            }
            breeze_builder_destroy(builder);
        }
        empty(&tracker);
    }
    printf("custom builder: %zu allocation failure positions\n", count);
}

static void test_custom_finalization_failures(void)
{
    tracker_t temporary = {0}, persistent = {0};
    const breeze_allocator_t a = descriptor(&temporary);
    const breeze_allocator_t b = descriptor(&persistent);
    for (size_t i = 1; i <= 5; ++i) {
        persistent.fail_at = i;
        persistent.calls = 0;
        breeze_builder_t* builder = breeze_builder_create_with_allocator(&a);
        TEST_ASSERT_NOT_NULL(builder);
        TEST_ASSERT_TRUE(populate(builder));
        const size_t live = temporary.bytes;
        TEST_ASSERT_NULL(breeze_builder_build_with_allocator(builder, &b));
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
        empty(&persistent);
        TEST_ASSERT_TRUE(temporary.bytes == live);
        TEST_ASSERT_NULL(breeze_builder_build(builder));
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(populate(builder));
        persistent.fail_at = 0;
        breeze_tree_t* result = breeze_builder_build_with_allocator(builder, &b);
        TEST_ASSERT_NOT_NULL(result);
        breeze_builder_destroy(builder);
        empty(&temporary);
        execute(result);
        breeze_tree_destroy(result);
        empty(&persistent);
    }
}

/* Preserve existing source and destination allocations while failing every
 * allocation in a second append, including moves of already populated vectors. */
static void test_cross_domain_append_failures(void)
{
    tracker_t source_storage = {0}, temporary = {0}, persistent = {0};
    const breeze_allocator_t a = descriptor(&source_storage);
    const breeze_allocator_t b = descriptor(&temporary);
    const breeze_allocator_t c = descriptor(&persistent);
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(populate(builder));
    breeze_tree_t* source = breeze_builder_build_with_allocator(builder, &a);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_destroy(builder);
    const size_t source_bytes = source_storage.bytes;
    const size_t source_calls = source_storage.calls;
    size_t positions = 0;
    for (size_t failure = 0;; ++failure) {
        temporary.calls = 0;
        temporary.fail_at = 0;
        builder = breeze_builder_create_with_allocator(&b);
        TEST_ASSERT_NOT_NULL(builder);
        TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
        TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
        const size_t before = temporary.calls;
        if (failure) {
            temporary.fail_at = before + failure;
        }
        const bool ok = breeze_builder_append_tree(builder, source);
        if (!failure) {
            TEST_ASSERT_TRUE(ok);
            positions = temporary.calls - before;
            TEST_ASSERT_TRUE(positions > 0);
        } else {
            TEST_ASSERT_FALSE(ok);
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
            TEST_ASSERT_FALSE(breeze_builder_end(builder));
            TEST_ASSERT_NULL(breeze_builder_build_with_allocator(builder, &c));
            empty(&persistent);
            TEST_ASSERT_TRUE(persistent.calls == 0);
        }
        /* Exercise both destruction and recovery at every failed position. */
        if (failure) {
            breeze_builder_destroy(builder);
            empty(&temporary);
            temporary.fail_at = 0;
            builder = breeze_builder_create_with_allocator(&b);
            TEST_ASSERT_NOT_NULL(builder);
            TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
            TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
            temporary.fail_at = temporary.calls + failure;
            TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, source));
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
            temporary.fail_at = 0;
            breeze_builder_reset(builder);
            TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
            breeze_tree_t* recovered = breeze_builder_build_with_allocator(builder, &c);
            TEST_ASSERT_NOT_NULL(recovered);
            execute(recovered);
            breeze_tree_destroy(recovered);
            empty(&persistent);
            persistent.calls = 0;
        }
        breeze_builder_destroy(builder);
        empty(&temporary);
        TEST_ASSERT_TRUE(source_storage.bytes == source_bytes);
        TEST_ASSERT_TRUE(source_storage.calls == source_calls);
        execute(source);
        if (failure == positions) {
            break;
        }
    }
    printf("cross-domain second append: %zu allocation failure positions (two cleanup paths)\n",
           positions);
    breeze_tree_destroy(source);
    empty(&source_storage);
}

static void test_cross_domain_finalization_failures(void)
{
    tracker_t source_storage = {0}, temporary = {0}, persistent = {0};
    const breeze_allocator_t a = descriptor(&source_storage);
    const breeze_allocator_t b = descriptor(&temporary);
    const breeze_allocator_t c = descriptor(&persistent);
    breeze_builder_t* builder = breeze_builder_create_with_allocator(&b);
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(populate(builder));
    breeze_tree_t* source = breeze_builder_build_with_allocator(builder, &a);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_destroy(builder);
    empty(&temporary);
    const size_t source_bytes = source_storage.bytes;
    const size_t source_calls = source_storage.calls;
    size_t positions = 0;
    for (size_t failure = 0;; ++failure) {
        for (unsigned recover = 0; recover < (failure ? 2u : 1u); ++recover) {
            persistent.calls = 0;
            persistent.fail_at = failure;
            builder = breeze_builder_create_with_allocator(&b);
            TEST_ASSERT_NOT_NULL(builder);
            TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
            TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
            TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
            TEST_ASSERT_TRUE(breeze_builder_end(builder));
            const size_t live = temporary.bytes;
            const size_t calls = temporary.calls;
            breeze_tree_t* result = breeze_builder_build_with_allocator(builder, &c);
            TEST_ASSERT_TRUE(temporary.bytes == live && temporary.calls == calls);
            if (!failure) {
                TEST_ASSERT_NOT_NULL(result);
                positions = persistent.calls;
                TEST_ASSERT_TRUE(positions > 0);
            } else {
                TEST_ASSERT_NULL(result);
                TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
                TEST_ASSERT_NULL(breeze_builder_build(builder));
                empty(&persistent);
                if (recover) {
                    persistent.fail_at = 0;
                    breeze_builder_reset(builder);
                    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
                    result = breeze_builder_build_with_allocator(builder, &c);
                    TEST_ASSERT_NOT_NULL(result);
                }
            }
            breeze_builder_destroy(builder);
            empty(&temporary);
            if (result) {
                execute(result);
                breeze_tree_destroy(result);
            }
            empty(&persistent);
            TEST_ASSERT_TRUE(source_storage.bytes == source_bytes);
            TEST_ASSERT_TRUE(source_storage.calls == source_calls);
            execute(source);
        }
        if (failure == positions) {
            break;
        }
    }
    printf("cross-domain finalization: %zu allocation failure positions (two cleanup paths)\n",
           positions);
    breeze_tree_destroy(source);
    empty(&source_storage);
}

typedef struct {
    unsigned generation;
    unsigned ticks;
    unsigned exits;
    unsigned reset_events;
    unsigned exit_events;
    bool active;
    bool destroying;
} agent_t;

static void agent_enter(void* context, const void* parameters, void* state)
{
    agent_t* agent = context;
    TEST_ASSERT_FALSE(agent->active);
    TEST_ASSERT_TRUE(*(const bool*)parameters);
    *(unsigned*)state = agent->generation;
    agent->active = true;
}

static breeze_status_t agent_tick(void* context, const void* parameters, void* state)
{
    agent_t* agent = context;
    TEST_ASSERT_TRUE(*(const bool*)parameters);
    TEST_ASSERT_TRUE(agent->active);
    TEST_ASSERT_EQUAL_UINT(agent->generation, *(unsigned*)state);
    ++agent->ticks;
    return BREEZE_RUNNING;
}

static void agent_exit(void* context, const void* parameters, void* state,
                       breeze_exit_reason_t reason)
{
    agent_t* agent = context;
    TEST_ASSERT_TRUE(*(const bool*)parameters);
    TEST_ASSERT_EQUAL_UINT(agent->generation, *(unsigned*)state);
    TEST_ASSERT_EQUAL_INT(BREEZE_EXIT_ABORTED, reason);
    TEST_ASSERT_TRUE(agent->active);
    TEST_ASSERT_TRUE(agent->destroying);
    if (breeze_trace_supported()) {
        TEST_ASSERT_EQUAL_UINT(1, agent->reset_events);
        TEST_ASSERT_EQUAL_UINT(0, agent->exit_events);
    }
    agent->active = false;
    ++agent->exits;
}

static void agent_trace(const breeze_instance_t* instance, const breeze_trace_event_t* event,
                        void* context)
{
    agent_t* agent = context;
    TEST_ASSERT_EQUAL_PTR(agent, breeze_instance_get_context(instance));
    if (event->kind == BREEZE_TRACE_INSTANCE_RESET) {
        TEST_ASSERT_TRUE(agent->destroying && agent->active);
        ++agent->reset_events;
    } else if (event->kind == BREEZE_TRACE_ACTION_EXIT) {
        TEST_ASSERT_TRUE(agent->destroying && !agent->active);
        TEST_ASSERT_EQUAL_UINT(1, agent->exits);
        TEST_ASSERT_EQUAL_INT(BREEZE_EXIT_ABORTED, event->reason);
        ++agent->exit_events;
    }
}

static void check_finished(void* context)
{
    agent_t* agent = context;
    TEST_ASSERT_FALSE(agent->active);
    TEST_ASSERT_EQUAL_UINT(1, agent->exits);
    if (breeze_trace_supported()) {
        TEST_ASSERT_EQUAL_UINT(1, agent->reset_events);
        TEST_ASSERT_EQUAL_UINT(1, agent->exit_events);
    }
}

static void test_mixed_population_churn(void)
{
    enum { COUNT = 24, ROUNDS = 12 };
    tracker_t temporary = {0}, source_storage = {0}, persistent = {0}, heap = {0};
    breeze_allocator_t a = descriptor(&temporary), b = descriptor(&source_storage);
    breeze_allocator_t c = descriptor(&persistent), d = descriptor(&heap);
    breeze_builder_t* builder = breeze_builder_create_with_allocator(&a);
    TEST_ASSERT_NOT_NULL(builder);
    const bool value = true;
    const breeze_action_desc_t desc = {
        .enter = agent_enter, .tick = agent_tick, .exit = agent_exit,
        .parameters = &value, .state_size = sizeof(unsigned),
        .state_alignment = _Alignof(unsigned),
    };
    TEST_ASSERT_TRUE(breeze_builder_action_copy(builder, &desc, sizeof(value)));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Running"));
    breeze_tree_t* source = breeze_builder_build_with_allocator(builder, &b);
    TEST_ASSERT_NOT_NULL(source);
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    breeze_tree_destroy(source);
    empty(&source_storage);
    breeze_tree_t* tree = breeze_builder_build_with_allocator(builder, &c);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    empty(&temporary);
    a = b = c = (breeze_allocator_t){0};
    const size_t size = breeze_instance_get_storage_size(tree);
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    TEST_ASSERT_TRUE(size > 0 && alignment > 0);
    const size_t stride = size + (alignment - size % alignment) % alignment + alignment;
    unsigned char* pool = malloc(stride * COUNT);
    TEST_ASSERT_NOT_NULL(pool);
    memset(pool, 0xa5, stride * COUNT);
    breeze_instance_t* instances[COUNT] = {0};
    agent_t agents[COUNT] = {{0}};
    const size_t definition_calls = persistent.calls;
    for (unsigned round = 0; round < ROUNDS; ++round) {
        for (size_t i = 0; i < COUNT; ++i) {
            if (instances[i]) {
                continue;
            }
            agents[i] = (agent_t){.generation = round * COUNT + (unsigned)i + 1u};
            if (i % 3 == 0) {
                instances[i] = breeze_instance_create(tree, &agents[i]);
            } else if (i % 3 == 1) {
                /* Inject failure while other instances may remain live. */
                const size_t live = heap.count;
                heap.fail_at = heap.calls + 1;
                TEST_ASSERT_NULL(breeze_instance_create_with_allocator(tree, &agents[i], &d));
                TEST_ASSERT_TRUE(heap.count == live);
                heap.fail_at = 0;
                instances[i] = breeze_instance_create_with_allocator(tree, &agents[i], &d);
            } else {
                instances[i] = breeze_instance_init(tree, &agents[i], pool + i * stride, stride);
            }
            TEST_ASSERT_NOT_NULL(instances[i]);
            if (breeze_trace_supported()) {
                TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE,
                    breeze_instance_set_trace(instances[i], agent_trace, &agents[i]));
            }
        }
        const size_t calls = heap.calls;
        const size_t live = heap.count;
        for (size_t i = 0; i < COUNT; ++i) {
            breeze_status_t status = BREEZE_FAILURE;
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instances[i], &status));
            TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
            TEST_ASSERT_TRUE(agents[i].active);
        }
        TEST_ASSERT_TRUE(heap.calls == calls && heap.count == live);
        TEST_ASSERT_TRUE(persistent.calls == definition_calls);
        for (size_t i = 0; i < COUNT; ++i) {
            if (round + 1 != ROUNDS && (i + round) % 4 != 0) {
                continue;
            }
            agents[i].destroying = true;
            if (i % 3 == 1) {
                heap.before_release = check_finished;
                heap.release_context = &agents[i];
            }
            breeze_instance_destroy(instances[i]);
            heap.before_release = NULL;
            heap.release_context = NULL;
            instances[i] = NULL;
            check_finished(&agents[i]);
            for (size_t j = size; j < stride; ++j) {
                TEST_ASSERT_EQUAL_HEX8(0xa5, pool[i * stride + j]);
            }
        }
    }
    empty(&heap);
    TEST_ASSERT_TRUE(heap.resizes == 0);
    free(pool);
    breeze_tree_destroy(tree);
    empty(&persistent);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_independent_domains);
    RUN_TEST(test_cross_domain_composition);
    RUN_TEST(test_invalid_descriptors);
    RUN_TEST(test_custom_builder_failures);
    RUN_TEST(test_custom_finalization_failures);
    RUN_TEST(test_cross_domain_append_failures);
    RUN_TEST(test_cross_domain_finalization_failures);
    RUN_TEST(test_mixed_population_churn);
    return UNITY_END();
}
