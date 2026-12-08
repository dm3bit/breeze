// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "unity.h"
#include <stdlib.h>
#include <string.h>

#define OK(call) TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE, (call))
#define INVALID(call) TEST_ASSERT_EQUAL(BREEZE_ERROR_INVALID_ARGUMENT, (call))

void setUp(void) {}
void tearDown(void) {}

static uint32_t rng = 19;
static uint32_t next(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static size_t reference(const breeze_schedule_slot_t* slots, size_t n, bool started,
                        uint64_t last, uint64_t frame, size_t* due)
{
    size_t count = 0;
    for (size_t i = 0; i < n; ++i) {
        const breeze_schedule_slot_t slot = slots[i];
        if (frame >= slot.phase && (!started ||
            frame - (frame - slot.phase) % slot.period > last)) due[count++] = i;
    }
    return count;
}

static void compare(breeze_scheduler_t* s, const breeze_schedule_slot_t* slots, size_t n,
                    bool started, uint64_t last, uint64_t frame, bool direct)
{
    size_t due[257], expected[257], written = SIZE_MAX;
    size_t count = reference(slots, n, started, last, frame, expected);
    OK(breeze_scheduler_collect(s, frame, due, n, &written,
                                direct ? BREEZE_SCHEDULE_DIRECT : BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(count, written);
    if (direct) {
        /* Independent insertion sort using the specified lexicographic order. */
        for (size_t i = 1; i < count; ++i) {
            size_t j = i, key = expected[i];
            while (j) {
                size_t prev = expected[j-1];
                if (slots[prev].period < slots[key].period ||
                    (slots[prev].period == slots[key].period &&
                     (slots[prev].phase < slots[key].phase ||
                      (slots[prev].phase == slots[key].phase && prev < key)))) break;
                expected[j] = prev;
                --j;
            }
            expected[j] = key;
        }
    }
    if (count) TEST_ASSERT_EQUAL_MEMORY(expected, due, count * sizeof(*due));
}

static void test_differential(void)
{
    const uint32_t configs[][5] = {{30, 1, 6, 2, 7}, {257, 3, 1, 63, 5}};
    const size_t sizes[] = {0, 1, 63, 64, 65, 257};
    for (size_t c = 0; c < 2; ++c) {
        const uint32_t* periods = configs[c];
        for (size_t z = 0; z < sizeof sizes / sizeof *sizes; ++z) {
            const size_t n = sizes[z];
            breeze_schedule_slot_t slots[257], mutable_slots[257];
            for (size_t i = 0; i < n; ++i) {
                uint32_t p = periods[next() % 5];
                slots[i] = (breeze_schedule_slot_t){p, next() % p};
                mutable_slots[i] = slots[i];
            }
            breeze_scheduler_t *ordered = NULL, *direct = NULL, *dynamic = NULL;
            OK(breeze_scheduler_create_static(slots, n, NULL, &ordered));
            OK(breeze_scheduler_create_static(slots, n, NULL, &direct));
            OK(breeze_scheduler_create_dynamic(slots, n, periods, 5, NULL, &dynamic));
            uint64_t last = 0;
            for (size_t step = 0; step < 240; ++step) {
                uint64_t frame = step == 239 ? UINT64_MAX : step == 0 ? 11 : last + 1 + (step % 5 == 0 ? next() % 400 : 0);
                if (n) {
                    for (size_t j = 0; j < 9; ++j) {
                        size_t slot = next() % n;
                        uint32_t p = periods[next() % 5];
                        if (j % 2) {
                            const breeze_schedule_slot_t f = {p, next() % p};
                            OK(breeze_scheduler_set(dynamic, slot, f));
                            mutable_slots[slot] = f;
                        } else {
                            OK(breeze_scheduler_set_period(dynamic, slot, p));
                            if (mutable_slots[slot].period != p) {
                                size_t counts[257] = {0};
                                for (size_t i = 0; i < n; ++i) if (mutable_slots[i].period == p) ++counts[mutable_slots[i].phase];
                                uint32_t best = 0;
                                for (uint32_t q = 1; q < p; ++q) if (counts[q] < counts[best]) best = q;
                                mutable_slots[slot] = (breeze_schedule_slot_t){p, best};
                            }
                        }
                    }
                }
                compare(ordered, slots, n, step != 0, last, frame, false);
                compare(direct, slots, n, step != 0, last, frame, true);
                compare(dynamic, mutable_slots, n, step != 0, last, frame, false);
                last = frame;
            }
            size_t written = 99, due[257] = {99};
            INVALID(breeze_scheduler_collect(dynamic, UINT64_MAX, due, n, &written, BREEZE_SCHEDULE_ORDERED));
            INVALID(breeze_scheduler_set(dynamic, 0, (breeze_schedule_slot_t){1,0}));
            INVALID(breeze_scheduler_set_period(dynamic, 0, 1));
            TEST_ASSERT_EQUAL_UINT(99, written);
            TEST_ASSERT_EQUAL_UINT(99, due[0]);
            breeze_scheduler_destroy(dynamic);
            breeze_scheduler_destroy(direct);
            breeze_scheduler_destroy(ordered);
        }
    }
}

static void test_balance_and_invalid(void)
{
    breeze_schedule_slot_t slots[] = {{3,99},{2,99},{3,99},{2,99},{3,99},{3,99}};
    const uint32_t expected[] = {0,0,1,1,2,0};
    OK(breeze_schedule_balance(slots, 6, NULL));
    for (size_t i = 0; i < 6; ++i) TEST_ASSERT_EQUAL_UINT(expected[i], slots[i].phase);
    const uint32_t periods[] = {2,3};
    const uint32_t duplicates[] = {2,2};
    const uint32_t overflow[] = {UINT32_MAX,1};
    breeze_scheduler_t* s = NULL;
    INVALID(breeze_scheduler_create_dynamic(slots, 6, duplicates, 2, NULL, &s));
    TEST_ASSERT_EQUAL(BREEZE_ERROR_OVERFLOW, breeze_scheduler_create_dynamic(slots, 6, overflow, 2, NULL, &s));
    INVALID(breeze_scheduler_create_dynamic(slots, 6, periods, 1, NULL, &s));
    TEST_ASSERT_NULL(s);
    OK(breeze_scheduler_create_dynamic(slots, 6, periods, 2, NULL, &s));
    size_t written = 99, due[6] = {99};
    INVALID(breeze_scheduler_collect(s, 0, due, 5, &written, BREEZE_SCHEDULE_ORDERED));
    INVALID(breeze_scheduler_collect(s, 0, due, 6, &written, BREEZE_SCHEDULE_DIRECT));
    INVALID(breeze_scheduler_set(s, 0, (breeze_schedule_slot_t){3,3}));
    INVALID(breeze_scheduler_set_period(s, 0, 4));
    TEST_ASSERT_EQUAL_UINT(99, written);
    TEST_ASSERT_EQUAL_UINT(99, due[0]);
    compare(s, slots, 6, false, 0, 0, false);
    INVALID(breeze_scheduler_collect(s, 0, due, 6, &written, BREEZE_SCHEDULE_ORDERED));
    breeze_scheduler_destroy(s);
    slots[5].period = 0;
    slots[0].phase = 99;
    INVALID(breeze_schedule_balance(slots, 6, NULL));
    TEST_ASSERT_EQUAL_UINT(99, slots[0].phase);
    INVALID(breeze_scheduler_create_static(slots, 6, NULL, &s));
    OK(breeze_scheduler_create_static(NULL, 0, NULL, &s));
    INVALID(breeze_scheduler_set_period(s, 0, 1));
    OK(breeze_scheduler_collect(s, 0, NULL, 0, &written, BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(0, written);
    breeze_scheduler_destroy(s);
}

static void test_sparse_and_terminal(void)
{
    breeze_schedule_slot_t slots[] = {{UINT32_MAX, UINT32_MAX - 1}, {1, 0}, {UINT32_MAX, 0}};
    const breeze_schedule_slot_t original[] = {{UINT32_MAX, UINT32_MAX - 1}, {1, 0}, {UINT32_MAX, 0}};
    breeze_scheduler_t* s = NULL;
    OK(breeze_scheduler_create_static(slots, 3, NULL, &s));
    slots[0] = (breeze_schedule_slot_t){1, 0};
    compare(s, original, 3, false, 0, 0, false);
    compare(s, original, 3, true, 0, UINT32_MAX - 1, false);
    compare(s, original, 3, true, UINT32_MAX - 1, UINT64_MAX - 1, false);
    compare(s, original, 3, true, UINT64_MAX - 1, UINT64_MAX, false);
    INVALID(breeze_scheduler_set(s, 0, (breeze_schedule_slot_t){1,0}));
    breeze_scheduler_destroy(s);
    OK(breeze_scheduler_create_dynamic(NULL, 0, NULL, 0, NULL, &s));
    size_t written = 99;
    OK(breeze_scheduler_collect(s, UINT64_MAX, NULL, 0, &written, BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(0, written);
    breeze_scheduler_destroy(s);
}

/* Exact allocation sizes and failure rollback. */
typedef union { max_align_t alignment; size_t size; } header_t;
typedef struct { size_t calls, fail, live; } alloc_t;
static void* allocate(void* context, size_t size)
{
    alloc_t* a = context;
    if (++a->calls == a->fail) return NULL;
    header_t* h = malloc(sizeof(*h) + size);
    if (!h) return NULL;
    h->size = size;
    ++a->live;
    return h+1;
}
static void deallocate(void* context, void* pointer, size_t size)
{
    alloc_t* a = context;
    header_t* h = (header_t*)pointer-1;
    TEST_ASSERT_EQUAL_UINT(h->size, size);
    --a->live;
    free(h);
}
static void* resize(void* context, void* pointer, size_t old, size_t size)
{
    (void)context; (void)pointer; (void)old; (void)size;
    TEST_FAIL_MESSAGE("unexpected resize");
    return NULL;
}
static void test_allocator(void)
{
    const breeze_schedule_slot_t slots[] = {{1,0},{2,1},{2,0}};
    const uint32_t periods[] = {1,2};
    for (size_t dynamic = 0; dynamic < 2; ++dynamic) {
        for (size_t fail = 1; fail <= 7; ++fail) {
            alloc_t a = {.fail = fail};
            const breeze_allocator_t allocator = {&a, allocate, resize, deallocate};
            breeze_scheduler_t* s = NULL;
            breeze_error_t error = dynamic ? breeze_scheduler_create_dynamic(slots,3,periods,2,&allocator,&s)
                                           : breeze_scheduler_create_static(slots,3,&allocator,&s);
            if (error == BREEZE_ERROR_NONE) {
                const size_t calls = a.calls;
                if (dynamic) OK(breeze_scheduler_set_period(s, 0, 2));
                size_t due[3], written;
                OK(breeze_scheduler_collect(s, 5, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
                TEST_ASSERT_EQUAL_UINT(calls, a.calls);
                breeze_scheduler_destroy(s);
            } else {
                TEST_ASSERT_EQUAL(BREEZE_ERROR_OUT_OF_MEMORY, error);
                TEST_ASSERT_NULL(s);
            }
            TEST_ASSERT_EQUAL_UINT(0, a.live);
        }
    }
    alloc_t a = {.fail=1};
    const breeze_allocator_t allocator = {&a,allocate,resize,deallocate};
    breeze_schedule_slot_t balanced[] = {{2,99}};
    TEST_ASSERT_EQUAL(BREEZE_ERROR_OUT_OF_MEMORY, breeze_schedule_balance(balanced,1,&allocator));
    TEST_ASSERT_EQUAL_UINT(99, balanced[0].phase);
}

static bool condition(void* context, const void* parameters)
{
    (void)parameters;
    ++*(unsigned*)context;
    return true;
}
static void test_batch_integration(void)
{
    breeze_builder_t* b = breeze_builder_create();
    TEST_ASSERT_NOT_NULL(b);
    TEST_ASSERT_TRUE(breeze_builder_condition(b, condition, NULL));
    breeze_tree_t* t = breeze_builder_build(b);
    TEST_ASSERT_NOT_NULL(t);
    const size_t stride = breeze_instance_get_storage_stride(t);
    unsigned char* base = malloc(5 * stride);
    TEST_ASSERT_NOT_NULL(base);
    unsigned visits[5] = {0};
    for (size_t i = 0; i < 5; ++i) TEST_ASSERT_NOT_NULL(breeze_instance_init(t, &visits[i], base+i*stride,stride));
    const breeze_batch_storage_t storage = {base,stride,5};
    breeze_schedule_slot_t slots[] = {{1,0},{2,0},{2,1},{3,0},{3,1}};
    breeze_scheduler_t* s = NULL;
    OK(breeze_scheduler_create_static(slots,5,NULL,&s));
    size_t due[5], written;
    breeze_batch_result_t results[5];
    for (uint64_t frame=0; frame<6; ++frame) {
        OK(breeze_scheduler_collect(s,frame,due,5,&written,BREEZE_SCHEDULE_ORDERED));
        OK(breeze_tick_indexed(&storage,due,written,results));
        for (size_t i=0;i<written;++i) {
            TEST_ASSERT_EQUAL(BREEZE_ERROR_NONE,results[i].error);
            TEST_ASSERT_EQUAL(BREEZE_SUCCESS,results[i].status);
        }
    }
    const unsigned expected[] = {6,3,3,2,2};
    TEST_ASSERT_EQUAL_MEMORY(expected,visits,sizeof visits);
    breeze_scheduler_destroy(s);
    for (size_t i=0;i<5;++i) breeze_instance_destroy((void*)(base+i*stride));
    free(base);
    breeze_tree_destroy(t);
    breeze_builder_destroy(b);
}

static void test_wake_differential(void)
{
    const uint32_t configs[][5] = {{1,2,6,30,7}, {257,3,1,63,5}};
    for (size_t c = 0; c < 2; ++c) {
        for (size_t n = 0; n <= 257; ++n) {
            breeze_schedule_slot_t slots[257];
            bool awake[257], pending[257] = {0};
            size_t due[257], expected[257];
            for (size_t i = 0; i < n; ++i) {
                uint32_t p = configs[c][next()%5];
                slots[i] = (breeze_schedule_slot_t){p,next()%p};
                awake[i] = true;
            }
            breeze_scheduler_t* s = NULL;
            OK(breeze_scheduler_create_dynamic(slots,n,configs[c],5,NULL,&s));
            OK(breeze_scheduler_enable_wake(s));
            uint64_t frame = 0, last = 0;
            for (unsigned step = 0; step < 120; ++step) {
                for (unsigned j = 0; n && j < 12; ++j) {
                    size_t i = next()%n;
                    switch (next()%3) {
                    case 0: awake[i] = !awake[i]; OK(breeze_scheduler_set_awake(s,i,awake[i])); break;
                    case 1: pending[i] = true; OK(breeze_scheduler_request(s,i)); OK(breeze_scheduler_request(s,i)); break;
                    default: {
                        uint32_t p = configs[c][next()%5];
                        slots[i] = (breeze_schedule_slot_t){p,next()%p};
                        OK(breeze_scheduler_set(s,i,slots[i])); break;
                    }
                    }
                }
                frame += step%7 == 0 ? 31 : 1;
                size_t count = 0, written = SIZE_MAX;
                for (size_t i = 0; i < n; ++i) {
                    bool periodic = false;
                    for (uint64_t f = step ? last+1 : 0; f <= frame; ++f) {
                        if (f%slots[i].period == slots[i].phase) periodic = true;
                    }
                    if (pending[i] || (awake[i] && periodic)) expected[count++] = i;
                    pending[i] = false;
                }
                due[0] = SIZE_MAX;
                if (n) INVALID(breeze_scheduler_collect(s,frame,due,n-1,&written,BREEZE_SCHEDULE_ORDERED));
                INVALID(breeze_scheduler_collect(s,frame,due,n,&written,BREEZE_SCHEDULE_DIRECT));
                TEST_ASSERT_EQUAL_UINT64(SIZE_MAX,written);
                TEST_ASSERT_EQUAL_UINT64(SIZE_MAX,due[0]);
                OK(breeze_scheduler_enable_wake(s)); /* must not reset flags */
                OK(breeze_scheduler_collect(s,frame,due,n,&written,BREEZE_SCHEDULE_ORDERED));
                TEST_ASSERT_EQUAL_UINT(count,written);
                if (count) TEST_ASSERT_EQUAL_MEMORY(expected,due,count*sizeof(*due));
                INVALID(breeze_scheduler_collect(s,frame,due,n,&written,BREEZE_SCHEDULE_ORDERED));
                last = frame;
            }
            size_t count = 0, written;
            for (size_t i = 0; i < n; ++i) if (awake[i]) expected[count++] = i;
            OK(breeze_scheduler_collect(s,UINT64_MAX,due,n,&written,BREEZE_SCHEDULE_ORDERED));
            TEST_ASSERT_EQUAL_UINT(count,written);
            if (count) TEST_ASSERT_EQUAL_MEMORY(expected,due,count*sizeof(*due));
            INVALID(breeze_scheduler_enable_wake(s));
            INVALID(breeze_scheduler_request(s,0));
            INVALID(breeze_scheduler_set_awake(s,0,true));
            breeze_scheduler_destroy(s);
        }
    }
}

static void test_wake_allocator_and_boundaries(void)
{
    const breeze_schedule_slot_t slot = {30,0};
    const uint32_t periods[] = {1,30};
    alloc_t a = {0};
    const breeze_allocator_t allocator = {&a,allocate,resize,deallocate};
    breeze_scheduler_t* s = NULL;
    OK(breeze_scheduler_create_static(&slot,1,NULL,&s));
    INVALID(breeze_scheduler_enable_wake(s));
    INVALID(breeze_scheduler_request(s,0));
    breeze_scheduler_destroy(s);
    OK(breeze_scheduler_create_dynamic(&slot,1,periods,2,&allocator,&s));
    INVALID(breeze_scheduler_request(s,0));
    INVALID(breeze_scheduler_set_awake(s,0,false));
    size_t due, written;
    OK(breeze_scheduler_collect(s,0,&due,1,&written,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(1,written);
    a.fail = a.calls+1;
    TEST_ASSERT_EQUAL(BREEZE_ERROR_OUT_OF_MEMORY,breeze_scheduler_enable_wake(s));
    INVALID(breeze_scheduler_request(s,0));
    OK(breeze_scheduler_collect(s,30,&due,1,&written,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(1,written);
    OK(breeze_scheduler_enable_wake(s));
    const size_t calls = a.calls;
    OK(breeze_scheduler_set_awake(s,0,false));
    OK(breeze_scheduler_request(s,0));
    OK(breeze_scheduler_set_period(s,0,1));
    OK(breeze_scheduler_enable_wake(s));
    INVALID(breeze_scheduler_request(s,1));
    OK(breeze_scheduler_collect(s,31,&due,1,&written,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(1,written);
    OK(breeze_scheduler_collect(s,32,&due,1,&written,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(0,written);
    OK(breeze_scheduler_set_awake(s,0,true));
    OK(breeze_scheduler_collect(s,33,&due,1,&written,BREEZE_SCHEDULE_ORDERED));
    TEST_ASSERT_EQUAL_UINT(1,written);
    TEST_ASSERT_EQUAL_UINT(calls,a.calls);
    breeze_scheduler_destroy(s);
    TEST_ASSERT_EQUAL_UINT(0,a.live);
}

/* Sparse occupied buckets, wraparound, gaps and the terminal frame. */
static void test_large_period_intervals(void)
{
    const uint32_t periods[] = {1, 100, 1000, 3000, 4093};
    const uint64_t frames[] = {
        0, 1, 98, 99, 100, 101, 997, 998, 1002, 1003,
        2999, 3000, 3001, 5998, 6002, 10000,
        UINT64_MAX - 3001, UINT64_MAX - 3000, UINT64_MAX - 1, UINT64_MAX
    };
    for (unsigned wake = 0; wake < 2; ++wake) {
        breeze_schedule_slot_t slots[257];
        bool awake[257];
        size_t due[257], expected[257];
        for (size_t i = 0; i < 257; ++i) {
            uint32_t p = periods[i % 4]; /* 4093 remains unused. */
            slots[i] = (breeze_schedule_slot_t){p, (uint32_t)((i * 137) % p)};
            awake[i] = true;
        }
        breeze_scheduler_t* s = NULL;
        OK(breeze_scheduler_create_dynamic(slots,257,periods,5,NULL,&s));
        if (wake) OK(breeze_scheduler_enable_wake(s));
        uint64_t last = 0;
        for (size_t step = 0; step < sizeof frames / sizeof *frames; ++step) {
            const uint64_t frame = frames[step];
            const size_t requested = (step * 17) % 257;
            const size_t changed = (step * 31) % 257;
            const uint32_t p = periods[step % 4];
            slots[changed] = (breeze_schedule_slot_t){p, (uint32_t)(frame % p)};
            OK(breeze_scheduler_set(s,changed,slots[changed]));
            if (wake) {
                awake[requested] = !awake[requested];
                OK(breeze_scheduler_set_awake(s,requested,awake[requested]));
                OK(breeze_scheduler_request(s,requested));
                OK(breeze_scheduler_request(s,requested));
            }
            size_t count = 0, written = SIZE_MAX;
            for (size_t i = 0; i < 257; ++i) {
                const breeze_schedule_slot_t slot = slots[i];
                const bool periodic = frame >= slot.phase && (!step ||
                    frame - (frame - slot.phase) % slot.period > last);
                if ((awake[i] && periodic) || (wake && i == requested)) expected[count++] = i;
            }
            OK(breeze_scheduler_collect(s,frame,due,257,&written,BREEZE_SCHEDULE_ORDERED));
            TEST_ASSERT_EQUAL_UINT(count,written);
            if (count) TEST_ASSERT_EQUAL_MEMORY(expected,due,count*sizeof(*due));
            last = frame;
        }
        breeze_scheduler_destroy(s);
    }
}

static void assert_membership(breeze_scheduler_t* s, size_t slot, uint32_t period, uint32_t phase)
{
    breeze_schedule_slot_t actual = {0};
    OK(breeze_scheduler_get(s, slot, &actual));
    TEST_ASSERT_EQUAL_UINT(period, actual.period);
    TEST_ASSERT_EQUAL_UINT(phase, actual.phase);
}

static void test_dynamic_membership_getter(void)
{
    /* Unsorted groups, both compact membership widths, first/last buckets. */
    const uint32_t configs[][3] = {{6, 1, 249}, {6, 1, 250}};
    for (size_t c = 0; c < 2; ++c) {
        const uint32_t* periods = configs[c];
        const breeze_schedule_slot_t slots[] = {{6, 0}, {1, 0}, {periods[2], periods[2] - 1}};
        alloc_t a = {0};
        const breeze_allocator_t allocator = {&a, allocate, resize, deallocate};
        breeze_scheduler_t* s = NULL;
        OK(breeze_scheduler_create_dynamic(slots, 3, periods, 3, &allocator, &s));
        OK(breeze_scheduler_enable_wake(s));
        const size_t calls = a.calls;
        for (size_t i = 0; i < 3; ++i) {
            assert_membership(s, i, slots[i].period, slots[i].phase);
        }
        OK(breeze_scheduler_set(s, 0, (breeze_schedule_slot_t){6, 5}));
        OK(breeze_scheduler_set_period(s, 0, 6));
        assert_membership(s, 0, 6, 5);
        OK(breeze_scheduler_set_period(s, 1, 6));
        assert_membership(s, 1, 6, 0);
        OK(breeze_scheduler_set_awake(s, 0, false));
        OK(breeze_scheduler_request(s, 0));
        assert_membership(s, 0, 6, 5);
        breeze_schedule_slot_t unchanged = {42, 17};
        INVALID(breeze_scheduler_get(NULL, 0, &unchanged));
        INVALID(breeze_scheduler_get(s, 3, &unchanged));
        INVALID(breeze_scheduler_get(s, 0, NULL));
        TEST_ASSERT_EQUAL_UINT(42, unchanged.period);
        TEST_ASSERT_EQUAL_UINT(17, unchanged.phase);
        size_t due[3], written;
        OK(breeze_scheduler_collect(s, 0, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
        TEST_ASSERT_EQUAL_UINT(2, written);
        TEST_ASSERT_EQUAL_UINT(0, due[0]);
        TEST_ASSERT_EQUAL_UINT(1, due[1]);
        OK(breeze_scheduler_collect(s, UINT64_MAX, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
        assert_membership(s, 0, 6, 5);
        assert_membership(s, 1, 6, 0);
        assert_membership(s, 2, periods[2], periods[2] - 1);
        TEST_ASSERT_EQUAL_UINT(calls, a.calls);
        breeze_scheduler_destroy(s);
        TEST_ASSERT_EQUAL_UINT(0, a.live);
    }
    breeze_scheduler_t* s = NULL;
    const breeze_schedule_slot_t slot = {1, 0};
    breeze_schedule_slot_t unchanged = {42, 17};
    OK(breeze_scheduler_create_static(&slot, 1, NULL, &s));
    INVALID(breeze_scheduler_get(s, 0, &unchanged));
    breeze_scheduler_destroy(s);
    s = NULL;
    OK(breeze_scheduler_create_dynamic(NULL, 0, NULL, 0, NULL, &s));
    INVALID(breeze_scheduler_get(s, 0, &unchanged));
    TEST_ASSERT_EQUAL_UINT(42, unchanged.period);
    TEST_ASSERT_EQUAL_UINT(17, unchanged.phase);
    breeze_scheduler_destroy(s);
}

static void test_period_change_reporting(void)
{
    const uint32_t configs[][3] = {{6, 1, 249}, {6, 1, 250}};
    for (size_t c = 0; c < 2; ++c) {
        const breeze_schedule_slot_t slots[] = {{6, 5}, {1, 0}, {6, 0}};
        breeze_scheduler_t* s = NULL;
        OK(breeze_scheduler_create_dynamic(slots, 3, configs[c], 3, NULL, &s));
        OK(breeze_scheduler_enable_wake(s));
        OK(breeze_scheduler_set_awake(s, 0, false));
        OK(breeze_scheduler_request(s, 0));
        bool changed = true;
        OK(breeze_scheduler_set_period_ex(s, 0, 6, &changed));
        TEST_ASSERT_FALSE(changed);
        assert_membership(s, 0, 6, 5);
        OK(breeze_scheduler_set_period_ex(s, 1, 6, &changed));
        TEST_ASSERT_TRUE(changed);
        assert_membership(s, 1, 6, 1);
        INVALID(breeze_scheduler_set_period_ex(s, 1, 7, &changed));
        INVALID(breeze_scheduler_set_period_ex(s, 3, 1, &changed));
        INVALID(breeze_scheduler_set_period_ex(NULL, 1, 1, &changed));
        INVALID(breeze_scheduler_set_period_ex(s, 1, 1, NULL));
        TEST_ASSERT_TRUE(changed);
        assert_membership(s, 1, 6, 1);
        OK(breeze_scheduler_set_period_ex(s, 0, 1, &changed));
        TEST_ASSERT_TRUE(changed);
        assert_membership(s, 0, 1, 0);
        size_t due[3], written;
        OK(breeze_scheduler_collect(s, 0, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
        TEST_ASSERT_EQUAL_UINT(2, written);
        TEST_ASSERT_EQUAL_UINT(0, due[0]);
        TEST_ASSERT_EQUAL_UINT(2, due[1]);
        OK(breeze_scheduler_collect(s, 1, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
        TEST_ASSERT_EQUAL_UINT(1, written);
        TEST_ASSERT_EQUAL_UINT(1, due[0]);
        OK(breeze_scheduler_collect(s, UINT64_MAX, due, 3, &written, BREEZE_SCHEDULE_ORDERED));
        changed = false;
        INVALID(breeze_scheduler_set_period_ex(s, 1, 1, &changed));
        INVALID(breeze_scheduler_set_period_ex(s, 1, 6, &changed));
        TEST_ASSERT_FALSE(changed);
        assert_membership(s, 1, 6, 1);
        breeze_scheduler_destroy(s);
    }
    breeze_scheduler_t* s = NULL;
    const breeze_schedule_slot_t slot = {1, 0};
    OK(breeze_scheduler_create_static(&slot, 1, NULL, &s));
    bool changed = true;
    INVALID(breeze_scheduler_set_period_ex(s, 0, 1, &changed));
    TEST_ASSERT_TRUE(changed);
    breeze_scheduler_destroy(s);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_differential);
    RUN_TEST(test_balance_and_invalid);
    RUN_TEST(test_sparse_and_terminal);
    RUN_TEST(test_allocator);
    RUN_TEST(test_batch_integration);
    RUN_TEST(test_wake_differential);
    RUN_TEST(test_wake_allocator_and_boundaries);
    RUN_TEST(test_large_period_intervals);
    RUN_TEST(test_dynamic_membership_getter);
    RUN_TEST(test_period_change_reporting);
    return UNITY_END();
}
