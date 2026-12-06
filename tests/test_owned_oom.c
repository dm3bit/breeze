// SPDX-License-Identifier: MIT
/* Linux test-only allocator interposition; no production hooks required. */
#include "breeze.h"
#include "breeze_inspect.h"
#include "unity.h"

#include <stdlib.h>

void* __real_malloc(size_t size);
void* __real_realloc(void* pointer, size_t size);

static bool armed;
static size_t remaining;

static bool fail_allocation(void)
{
    if (!armed) {
        return false;
    }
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_append_allocation_failures);
    RUN_TEST(test_build_allocation_failures);
    RUN_TEST(test_metadata_allocation_failures);
    return UNITY_END();
}
