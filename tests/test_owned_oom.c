// SPDX-License-Identifier: MIT
/* Linux test-only allocator interposition; no production hooks required. */
#include "breeze.h"
#include "breeze_allocator.h"
#include "breeze_inspect.h"
#include "unity.h"

#include <stdlib.h>
#include <stdio.h>

void* __real_malloc(size_t size);
void* __real_realloc(void* pointer, size_t size);

static bool armed;
static size_t remaining;
static size_t attempts;

static bool fail_allocation(void)
{
    if (!armed) {
        return false;
    }
    ++attempts;
    if (remaining != 0) {
        --remaining;
        return false;
    }
    return true;
}

void* __wrap_malloc(size_t size)
{
    return fail_allocation() ? NULL : __real_malloc(size);
}

void* __wrap_realloc(void* pointer, size_t size)
{
    return fail_allocation() ? NULL : __real_realloc(pointer, size);
}

static bool condition(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}

void setUp(void)
{
    armed = false;
}

void tearDown(void)
{
    armed = false;
}

static void test_append_allocation_failures(void)
{
    const bool value = true;
    /* Entry, copied bytes, and initial node-array allocation. */
    for (size_t i = 0; i < 3; ++i) {
        breeze_builder_t* builder = breeze_builder_create();
        TEST_ASSERT_NOT_NULL(builder);
        remaining = i;
        armed = true;
        const bool ok = breeze_builder_condition_copy(builder, condition, &value, sizeof(value));
        armed = false;
        TEST_ASSERT_FALSE(ok);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
        TEST_ASSERT_NULL(breeze_builder_build(builder));
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &value, sizeof(value)));
        breeze_tree_t* tree = breeze_builder_build(builder);
        TEST_ASSERT_NOT_NULL(tree);
        breeze_tree_destroy(tree);
        breeze_builder_destroy(builder);
    }
}

static void test_build_allocation_failures(void)
{
    const bool value = true;
    /* Tree header, node array, sparse stateful index, owned parameter block. */
    for (size_t i = 0; i < 4; ++i) {
        breeze_builder_t* builder = breeze_builder_create();
        TEST_ASSERT_NOT_NULL(builder);
        TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &value, sizeof(value)));
        TEST_ASSERT_TRUE(breeze_builder_end(builder));
        remaining = i;
        armed = true;
        breeze_tree_t* tree = breeze_builder_build(builder);
        armed = false;
        TEST_ASSERT_NULL(tree);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &value, sizeof(value)));
        tree = breeze_builder_build(builder);
        TEST_ASSERT_NOT_NULL(tree);
        breeze_builder_destroy(builder);
        breeze_instance_t* instance = breeze_instance_create(tree, NULL);
        TEST_ASSERT_NOT_NULL(instance);
        breeze_status_t status = BREEZE_FAILURE;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
        TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
        breeze_instance_destroy(instance);
        breeze_tree_destroy(tree);
    }
}

static void test_metadata_allocation_failures(void)
{
    const bool value = true;
    for (size_t i = 0; i < 2; ++i) {
        breeze_builder_t* builder = breeze_builder_create();
        TEST_ASSERT_NOT_NULL(builder);
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &value));
        remaining = i;
        armed = true;
        const bool ok = breeze_builder_set_node_name(builder, "Name");
        armed = false;
        TEST_ASSERT_FALSE(ok);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
        TEST_ASSERT_NULL(breeze_builder_build(builder));
        breeze_builder_reset(builder);
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &value));
        TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Recovered"));
        breeze_tree_t* tree = breeze_builder_build(builder);
        TEST_ASSERT_NOT_NULL(tree);
        breeze_tree_destroy(tree);
        breeze_builder_destroy(builder);
    }
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &value, sizeof(value)));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Name"));
    /* Header, nodes, owned parameters, then metadata block. */
    remaining = 3;
    armed = true;
    breeze_tree_t* tree = breeze_builder_build(builder);
    armed = false;
    TEST_ASSERT_NULL(tree);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &value));
    tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
}

/* Large enough to force multiple node and metadata vector reallocations.
 * Both owned leaf kinds, borrowed leaves, names and ID-only records occur. */
static breeze_status_t action(void* context, const void* parameters, void* state)
{
    (void)state;
    return condition(context, parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
}

static const bool true_value = true;

static breeze_tree_t* make_composition_source(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    TEST_ASSERT_TRUE(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
    TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Reusable"));
    for (size_t i = 0; i < 20; ++i) {
        const breeze_action_desc_t desc = {.tick = action, .parameters = &true_value};
        TEST_ASSERT_TRUE(breeze_builder_condition_copy(builder, condition, &true_value, sizeof(true_value)));
        TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Condition"));
        TEST_ASSERT_TRUE(breeze_builder_action_copy(builder, &desc, sizeof(true_value)));
        TEST_ASSERT_TRUE(breeze_builder_set_node_name(builder, "Action"));
        TEST_ASSERT_TRUE(breeze_builder_condition(builder, condition, &true_value));
        TEST_ASSERT_TRUE(breeze_builder_set_node_id(builder, (uint64_t)i + 1u));
    }
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    return tree;
}

static void verify_source(const breeze_tree_t* tree)
{
    TEST_ASSERT_EQUAL_UINT(61, breeze_tree_get_node_count(tree));
    breeze_node_info_t info;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(tree, 0, &info));
    TEST_ASSERT_EQUAL_STRING("Reusable", info.name);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tree_inspect_node(tree, 60, &info));
    TEST_ASSERT_EQUAL_UINT(20, info.id);
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    TEST_ASSERT_NOT_NULL(instance);
    breeze_status_t status = BREEZE_FAILURE;
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instance, &status));
    TEST_ASSERT_EQUAL_INT(BREEZE_SUCCESS, status);
    breeze_instance_destroy(instance);
}

static breeze_builder_t* make_destination(const breeze_tree_t* source, bool prefix)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    if (prefix) {
        TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
        TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    }
    return builder;
}

static void verify_recovery(breeze_builder_t* builder, const breeze_tree_t* source)
{
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
    TEST_ASSERT_FALSE(breeze_builder_append_tree(builder, NULL));
    TEST_ASSERT_FALSE(breeze_builder_end(builder));
    TEST_ASSERT_FALSE(breeze_builder_set_node_name(builder, "Rejected"));
    TEST_ASSERT_NULL(breeze_builder_build(builder));
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
    breeze_builder_reset(builder);
    TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_builder_get_error(builder));
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    verify_source(tree);
    breeze_tree_destroy(tree);
}

static void sweep_append(bool prefix)
{
    breeze_tree_t* source = make_composition_source();
    breeze_builder_t* builder = make_destination(source, prefix);
    /* Count actual allocations in a successful operation, then fail each. */
    remaining = SIZE_MAX;
    attempts = 0;
    armed = true;
    const bool ok = breeze_builder_append_tree(builder, source);
    armed = false;
    const size_t count = attempts;
    TEST_ASSERT_TRUE(ok);
    TEST_ASSERT_TRUE(count > 100);
    breeze_builder_destroy(builder);
    for (size_t i = 0; i < count; ++i) {
        /* Exercise direct destruction and reset/reuse at every position. */
        for (size_t recover = 0; recover < 2; ++recover) {
            builder = make_destination(source, prefix);
            remaining = i;
            attempts = 0;
            armed = true;
            const bool appended = breeze_builder_append_tree(builder, source);
            armed = false;
            TEST_ASSERT_FALSE(appended);
            TEST_ASSERT_EQUAL_UINT(i + 1u, attempts);
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
            TEST_ASSERT_NULL(breeze_builder_build(builder));
            if (recover) {
                verify_recovery(builder, source);
            }
            breeze_builder_destroy(builder);
            verify_source(source);
        }
    }
    printf("composition append (%s): %zu allocation failure positions\n", prefix ? "second child" : "root", count);
    breeze_tree_destroy(source);
}

static void test_composition_append_failures(void)
{
    sweep_append(false);
    sweep_append(true);
}

static breeze_builder_t* finalized_builder(const breeze_tree_t* source)
{
    breeze_builder_t* builder = make_destination(source, true);
    TEST_ASSERT_TRUE(breeze_builder_append_tree(builder, source));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    return builder;
}

static void test_composition_finalization_failures(void)
{
    breeze_tree_t* source = make_composition_source();
    breeze_builder_t* builder = finalized_builder(source);
    remaining = SIZE_MAX;
    attempts = 0;
    armed = true;
    breeze_tree_t* tree = breeze_builder_build(builder);
    armed = false;
    const size_t count = attempts;
    TEST_ASSERT_NOT_NULL(tree);
    TEST_ASSERT_EQUAL_UINT(5, count);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
    for (size_t i = 0; i < count; ++i) {
        for (size_t recover = 0; recover < 2; ++recover) {
            builder = finalized_builder(source);
            remaining = i;
            attempts = 0;
            armed = true;
            tree = breeze_builder_build(builder);
            armed = false;
            TEST_ASSERT_NULL(tree);
            TEST_ASSERT_EQUAL_UINT(i + 1u, attempts);
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_OUT_OF_MEMORY, breeze_builder_get_error(builder));
            TEST_ASSERT_NULL(breeze_builder_build(builder));
            if (recover) {
                verify_recovery(builder, source);
            }
            breeze_builder_destroy(builder);
            verify_source(source);
        }
    }
    printf("composition finalization: %zu allocation failure positions\n", count);
    breeze_tree_destroy(source);
}

static void test_default_allocator_failure(void)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    remaining = 0;
    attempts = 0;
    armed = true;
    void* failed = allocator.allocate(allocator.context, 32);
    armed = false;
    TEST_ASSERT_NULL(failed);
    TEST_ASSERT_EQUAL_UINT(1, attempts);

    unsigned char* data = allocator.allocate(allocator.context, 32);
    TEST_ASSERT_NOT_NULL(data);
    for (size_t i = 0; i < 32; ++i) {
        data[i] = (unsigned char)i;
    }
    remaining = 0;
    attempts = 0;
    armed = true;
    failed = allocator.reallocate(allocator.context, data, 32, 64);
    armed = false;
    TEST_ASSERT_NULL(failed);
    TEST_ASSERT_EQUAL_UINT(1, attempts);
    for (size_t i = 0; i < 32; ++i) {
        TEST_ASSERT_EQUAL_UINT8((unsigned char)i, data[i]);
    }
    allocator.deallocate(allocator.context, data, 32);
}

static breeze_status_t allocation_free_action(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

/* Interpose the actual C heap entry points, not only custom allocator calls.
 * No Unity assertions or allocation-performing application callbacks run while armed. */
static void test_instance_execution_without_allocations(void)
{
    breeze_builder_t* builder = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(builder);
    const breeze_action_desc_t action = {.tick = allocation_free_action};
    TEST_ASSERT_TRUE(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &action));
    TEST_ASSERT_TRUE(breeze_builder_action(builder, &action));
    TEST_ASSERT_TRUE(breeze_builder_end(builder));
    breeze_tree_t* tree = breeze_builder_build(builder);
    TEST_ASSERT_NOT_NULL(tree);
    breeze_builder_destroy(builder);
    const breeze_allocator_t allocator = breeze_allocator_default();
    const size_t size = breeze_instance_get_storage_size(tree);
    remaining = 0;
    attempts = 0;
    armed = true;
    breeze_instance_t* failed = breeze_instance_create(tree, NULL);
    armed = false;
    TEST_ASSERT_NULL(failed);
    TEST_ASSERT_EQUAL_UINT(1, attempts);
    attempts = 0;
    armed = true;
    failed = breeze_instance_create_with_allocator(tree, NULL, &allocator);
    armed = false;
    TEST_ASSERT_NULL(failed);
    TEST_ASSERT_EQUAL_UINT(1, attempts);
    void* storage = malloc(size);
    TEST_ASSERT_NOT_NULL(storage);
    breeze_instance_t* instances[3] = {
        breeze_instance_create(tree, NULL),
        breeze_instance_create_with_allocator(tree, NULL, &allocator),
        NULL,
    };
    TEST_ASSERT_NOT_NULL(instances[0]);
    TEST_ASSERT_NOT_NULL(instances[1]);
    attempts = 0;
    remaining = 0;
    armed = true;
    instances[2] = breeze_instance_init(tree, NULL, storage, size);
    armed = false;
    TEST_ASSERT_NOT_NULL(instances[2]);
    TEST_ASSERT_EQUAL_UINT(0, attempts);
    for (size_t i = 0; i < 3; ++i) {
        for (size_t j = 0; j < 16; ++j) {
            breeze_status_t status = BREEZE_FAILURE;
            attempts = 0;
            armed = true;
            const breeze_error_t error = breeze_tick(instances[i], &status);
            armed = false;
            TEST_ASSERT_EQUAL_UINT(0, attempts);
            TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, error);
            TEST_ASSERT_EQUAL_INT(BREEZE_RUNNING, status);
        }
        attempts = 0;
        armed = true;
        const breeze_error_t error = breeze_instance_abort(instances[i]);
        armed = false;
        TEST_ASSERT_EQUAL_UINT(0, attempts);
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, error);
        breeze_status_t status;
        TEST_ASSERT_EQUAL_INT(BREEZE_ERROR_NONE, breeze_tick(instances[i], &status));
        attempts = 0;
        armed = true;
        breeze_instance_destroy(instances[i]);
        armed = false;
        TEST_ASSERT_EQUAL_UINT(0, attempts);
    }
    free(storage);
    breeze_tree_destroy(tree);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_default_allocator_failure);
    RUN_TEST(test_instance_execution_without_allocations);
    RUN_TEST(test_append_allocation_failures);
    RUN_TEST(test_build_allocation_failures);
    RUN_TEST(test_metadata_allocation_failures);
    RUN_TEST(test_composition_append_failures);
    RUN_TEST(test_composition_finalization_failures);
    return UNITY_END();
}
