// SPDX-License-Identifier: MIT
#include "bt11p5_2_schedule.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); abort(); } } while (0)

static size_t comparisons;
static bt52_order_t ordered_mode = BT52_ORDERED;
static uint32_t rng = UINT32_C(0x5eeda123);

static uint32_t random_u32(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static int compare_index(const void* a, const void* b)
{
    const size_t x = *(const size_t*)a, y = *(const size_t*)b;
    return (x > y) - (x < y);
}

static void reject(bt52_schedule_t* s, uint64_t frame, size_t* out,
                   size_t capacity, size_t* written, bt52_order_t order)
{
    const bool started = s->started;
    const uint64_t last = s->last_frame;
    const size_t old = *written;
    CHECK(!bt52_collect(s, frame, out, capacity, written, order));
    CHECK(s->started == started && s->last_frame == last && *written == old);
}

static void run_case(const bt51_slot_t* slots, size_t count,
                     const uint64_t* frames, size_t frame_count)
{
    bt51_schedule_t ref;
    bt52_schedule_t ordered = {0}, direct = {0};
    CHECK(bt51_init(&ref, slots, count));
    CHECK(bt52_init(&ordered, slots, count));
    CHECK(bt52_init(&direct, slots, count));
    const size_t bytes = (count ? count : 1) * sizeof(size_t);
    size_t* expected = malloc(bytes);
    size_t* actual = malloc(bytes);
    size_t* unordered = malloc(bytes);
    CHECK(expected && actual && unordered);
    for (size_t f = 0; f < frame_count; ++f) {
        const uint64_t frame = frames[f];
        size_t n = SIZE_MAX, m = SIZE_MAX, k = SIZE_MAX;
        for (size_t j = 0; j < count; ++j) actual[j] = unordered[j] = SIZE_MAX;
        if (count) {
            reject(&ordered, frame, actual, count-1, &m, ordered_mode);
            reject(&direct, frame, unordered, count-1, &k, BT52_DIRECT);
            reject(&ordered, frame, NULL, count, &m, ordered_mode);
        }
        reject(&ordered, frame, actual, count, &m, (bt52_order_t)99);
        for (size_t j = 0; j < count; ++j) CHECK(actual[j] == SIZE_MAX && unordered[j] == SIZE_MAX);
        CHECK(!bt52_collect(&ordered, frame, actual, count, NULL, ordered_mode));
        CHECK(bt51_collect(&ref, frame, expected, count, &n));
        CHECK(bt52_collect(&ordered, frame, actual, count, &m, ordered_mode));
        CHECK(bt52_collect(&direct, frame, unordered, count, &k, BT52_DIRECT));
        CHECK(n == m && n == k);
        CHECK(memcmp(expected, actual, n*sizeof(size_t)) == 0);
        qsort(unordered, k, sizeof(size_t), compare_index);
        CHECK(memcmp(expected, unordered, n*sizeof(size_t)) == 0);
        for (size_t j = n; j < count; ++j) CHECK(actual[j] == SIZE_MAX && unordered[j] == SIZE_MAX);
        reject(&ordered, frame, actual, count, &m, ordered_mode);
        reject(&direct, frame, unordered, count, &k, BT52_DIRECT);
        if (frame) reject(&ordered, frame-1, actual, count, &m, ordered_mode);
        CHECK(memcmp(expected, actual, n*sizeof(size_t)) == 0);
        CHECK(memcmp(expected, unordered, n*sizeof(size_t)) == 0);
        ++comparisons;
    }
    free(expected);
    free(actual);
    free(unordered);
    bt52_destroy(&ordered);
    bt52_destroy(&direct);
    bt52_destroy(&direct);
    CHECK(!ordered.indices && !ordered.count && !ordered.started);
}

static void run_suite(void)
{
    const uint64_t edge[] = {0, 1, 2, 5, 6, 29, 30, 31, 100, UINT32_MAX-2u,
                             UINT32_MAX, UINT64_MAX-1u, UINT64_MAX};
    const uint64_t late[] = {29, 30, 31, 100, UINT64_MAX};
    const uint64_t terminal[] = {UINT64_MAX};
    const bt51_slot_t sparse[] = {{UINT32_MAX, UINT32_MAX-1u}, {1,0}, {UINT32_MAX,0},
                                  {UINT32_MAX,17}, {6,5}, {6,1}, {6,1}};
    run_case(NULL, 0, edge, sizeof(edge)/sizeof(*edge));
    run_case(sparse, 1, edge, sizeof(edge)/sizeof(*edge));
    run_case(sparse, 7, edge, sizeof(edge)/sizeof(*edge));
    run_case(sparse, 7, late, sizeof(late)/sizeof(*late));
    run_case(sparse, 7, terminal, 1);
    uint64_t frames[512] = {0};
    for (size_t i = 1; i < 512; ++i) frames[i] = frames[i-1] + 1u + (i % 5 == 0 ? random_u32()%40u : 0u);
    bt51_slot_t slots[1025];
    const uint32_t periods[] = {1,2,6,30};
    const size_t counts[] = {1, 19, 20, 39, 257, 1025};
    for (size_t mode = 0; mode < 6; ++mode) {
        for (size_t i = 0; i < 1025; ++i) {
            uint32_t p;
            switch (mode) {
                case 0: p = periods[i%20 == 0 ? 0 : i%20 < 4 ? 1 : i%20 < 10 ? 2 : 3]; break;
                case 1: p = 1; break;
                case 2: p = 30; break;
                case 3: p = 1u + random_u32()%257u; break;
                case 4: p = random_u32() | 1u; break;
                default: p = i%20 ? 30u : 1u; break;
            }
            slots[i] = (bt51_slot_t){p, random_u32()%p};
        }
        for (size_t c = 0; c < sizeof(counts)/sizeof(*counts); ++c) {
            run_case(slots, counts[c], frames, 512);
            run_case(slots, counts[c], edge, sizeof(edge)/sizeof(*edge));
        }
    }
    /* Exhaustively exercise interval selection across small periods and phases. */
    for (uint32_t p = 1; p <= 12; ++p) {
        for (uint32_t phase = 0; phase < p; ++phase) slots[phase] = (bt51_slot_t){p,phase};
        for (uint32_t start = 0; start < 2*p; ++start) {
            for (uint32_t delta = 1; delta <= 2*p; ++delta) {
                const uint64_t pair[] = {start, start+delta};
                run_case(slots, p, pair, 2);
            }
        }
    }
    /* Exact reference population assignment, including balanced phase ordinals. */
    const size_t large_count = 100000;
    bt51_slot_t* large = malloc(large_count * sizeof(*large));
    CHECK(large);
    size_t ordinal[4] = {0};
    for (size_t i = 0; i < large_count; ++i) {
        size_t group = i%20 == 0 ? 0 : i%20 < 4 ? 1 : i%20 < 10 ? 2 : 3;
        large[i] = (bt51_slot_t){periods[group], (uint32_t)(ordinal[group]++ % periods[group])};
    }
    uint64_t consecutive[120];
    for (size_t i = 0; i < 120; ++i) consecutive[i] = i;
    run_case(large, large_count, consecutive, 120);
    run_case(large, large_count, edge, sizeof(edge)/sizeof(*edge));
    free(large);
    bt52_schedule_t s = {0};
    const bt51_slot_t bad[] = {{0,0},{3,3}};
    CHECK(!bt52_init(&s, bad, 1));
    CHECK(!bt52_init(&s, bad+1, 1));
    CHECK(!bt52_init(&s, NULL, 1));
    CHECK(!bt52_init(NULL, NULL, 0));
#if SIZE_MAX > UINT32_MAX
    CHECK(!bt52_init(&s, sparse, (size_t)UINT32_MAX+1u));
#endif
    CHECK(!s.indices && !s.count);
    CHECK(bt52_init(&s, NULL, 0));
    size_t n = 1;
    CHECK(bt52_collect(&s, 0, NULL, 0, &n, ordered_mode) && n == 0);
    bt52_destroy(&s);
    CHECK(bt52_init(&s, sparse, 7));
    bt52_destroy(&s);
    /* Force partial selections with 2, 3, 4 and 5 nonempty runs,
     * uneven run lengths and noncontiguous agent indices. */
    for (uint32_t width = 2; width <= 5; ++width) {
        for (size_t i = 0; i < 31; ++i) {
            const uint32_t period = (uint32_t)(i % width) + 2u;
            slots[i] = (bt51_slot_t){period, i % 7 == 0 ? 1u : 0u};
        }
        const uint64_t partial[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 99};
        run_case(slots, 31, partial, sizeof(partial)/sizeof(*partial));
    }
}

int main(void)
{
    const bt52_order_t modes[] = {BT52_ORDERED, BT52_ORDERED_FAST, BT52_ORDERED_SMALL};
    for (size_t i = 0; i < sizeof(modes)/sizeof(*modes); ++i) {
        ordered_mode = modes[i];
        comparisons = 0;
        rng = UINT32_C(0x5eeda123);
        run_suite();
        printf("BT11P.5.2b.1: mode %d: %zu differential frames (ordered and direct): PASS\n",
               (int)ordered_mode, comparisons);
    }
    return 0;
}
