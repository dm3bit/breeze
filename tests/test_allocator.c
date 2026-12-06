// SPDX-License-Identifier: MIT
#include "breeze_allocator.h"
#include "unity.h"

#include <stdint.h>
#include <string.h>

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_descriptor(void)
{
    breeze_allocator_t allocator = breeze_allocator_default();
    TEST_ASSERT_TRUE(breeze_allocator_is_valid(&allocator));
    TEST_ASSERT_NULL(allocator.context);
    TEST_ASSERT_FALSE(breeze_allocator_is_valid(NULL));

    breeze_allocator_t invalid = {0};
    TEST_ASSERT_FALSE(breeze_allocator_is_valid(&invalid));
    invalid = allocator;
    invalid.allocate = NULL;
    TEST_ASSERT_FALSE(breeze_allocator_is_valid(&invalid));
    invalid = allocator;
    invalid.reallocate = NULL;
    TEST_ASSERT_FALSE(breeze_allocator_is_valid(&invalid));
    invalid = allocator;
    invalid.deallocate = NULL;
    TEST_ASSERT_FALSE(breeze_allocator_is_valid(&invalid));

    int context = 1;
    allocator.context = &context;
    TEST_ASSERT_TRUE(breeze_allocator_is_valid(&allocator));
    TEST_ASSERT_NULL(breeze_allocator_default().context);
}

static void test_alignment(void)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    for (size_t size = 1; size <= 256; ++size) {
        void* pointer = allocator.allocate(allocator.context, size);
        TEST_ASSERT_NOT_NULL(pointer);
        if (size >= sizeof(max_align_t)) {
            TEST_ASSERT_TRUE((uintptr_t)pointer % _Alignof(max_align_t) == 0);
        }
        memset(pointer, 0xa5, size);
        allocator.deallocate(allocator.context, pointer, size);
    }
}

static void test_resize(void)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    unsigned char* data = allocator.allocate(allocator.context, 31);
    TEST_ASSERT_NOT_NULL(data);
    for (size_t i = 0; i < 31; ++i) {
        data[i] = (unsigned char)i;
    }

    unsigned char* resized = allocator.reallocate(allocator.context, data, 31, 257);
    if (!resized) {
        allocator.deallocate(allocator.context, data, 31);
        TEST_FAIL_MESSAGE("Growing allocation failed");
        return;
    }
    TEST_ASSERT_TRUE((uintptr_t)resized % _Alignof(max_align_t) == 0);
    for (size_t i = 0; i < 31; ++i) {
        TEST_ASSERT_EQUAL_UINT8((unsigned char)i, resized[i]);
    }
    memset(resized + 31, 0x5a, 226);
    data = allocator.reallocate(allocator.context, resized, 257, 17);
    if (!data) {
        allocator.deallocate(allocator.context, resized, 257);
        TEST_FAIL_MESSAGE("Shrinking allocation failed");
        return;
    }
    if (17u >= sizeof(max_align_t)) {
        TEST_ASSERT_TRUE((uintptr_t)data % _Alignof(max_align_t) == 0);
    }
    for (size_t i = 0; i < 17; ++i) {
        TEST_ASSERT_EQUAL_UINT8((unsigned char)i, data[i]);
    }
    allocator.deallocate(allocator.context, data, 17);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_descriptor);
    RUN_TEST(test_alignment);
    RUN_TEST(test_resize);
    return UNITY_END();
}
