// SPDX-License-Identifier: MIT
#include "bt11p5_3_weighted.h"
#include "bt11p5_3_phase.h"
#include "bt11p5_2_schedule.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); abort(); } } while (0)

/* Fixtures deliberately include phase-correlated and clustered costs. */
static uint16_t weight(size_t i, size_t n, unsigned pattern)
{
    switch (pattern) {
    case 0: return 1;
    case 1: return (uint16_t)(1u << ((i * 17u + i / 7u) % 4u));
    case 2: return i % 30 == 0 ? 8 : 1;
    case 3: return i < n / 4 ? 8 : 1;
    case 4: return i % 3 == 0 ? UINT16_MAX : 1;
    default: return UINT16_MAX;
    }
}

static void assign(bt51_slot_t* slots, const uint16_t* w, size_t n,
                   const char* dist, unsigned policy)
{
    CHECK(bt53_assign(slots, n, dist, policy == 1 ? "load_aware" : "balanced_ordinal", 42));
    if (policy >= 2) CHECK(bt53_assign_weighted(slots, w, n,
        policy == 2 ? BT53_WEIGHTED_GREEDY : BT53_WEIGHTED_LOCALITY));
}

static void cycle(const bt51_slot_t* slots, const uint16_t* w, size_t n,
                  uint64_t* loads, size_t* counts, bool differential)
{
    uint64_t expected = 0, actual = 0;
    size_t expected_count = 0, actual_count = 0;
    for (size_t i = 0; i < n; ++i) {
        CHECK(slots[i].phase < slots[i].period);
        expected += (uint64_t)w[i] * (30u / slots[i].period);
        expected_count += 30u / slots[i].period;
    }
    bt51_schedule_t ref = {0};
    bt52_schedule_t grouped = {0};
    size_t* due = NULL;
    if (differential) {
        due = malloc((n ? n : 1) * sizeof(*due));
        CHECK(due && bt51_init(&ref, slots, n) && bt52_init(&grouped, slots, n));
    }
    for (uint64_t f = 0; f < 30; ++f) {
        uint64_t sum = 0;
        size_t count = 0, a = 0, b = 0;
        if (differential) CHECK(bt51_collect(&ref, f, due, n, &a));
        for (size_t i = 0; i < n; ++i) if (f % slots[i].period == slots[i].phase) {
            if (differential) CHECK(count < a && due[count] == i);
            ++count;
            sum += w[i];
        }
        if (differential) {
            CHECK(a == count && bt52_collect(&grouped, f, due, n, &b, BT52_ORDERED_SMALL));
            CHECK(b == count);
            size_t j = 0;
            for (size_t i = 0; i < n; ++i) if (f % slots[i].period == slots[i].phase)
                CHECK(due[j++] == i);
        }
        loads[f] = sum; counts[f] = count;
        actual += sum; actual_count += count;
    }
    CHECK(actual == expected && actual_count == expected_count);
    if (differential) { bt52_destroy(&grouped); free(due); }
}

static void check_case(size_t n, const char* dist, unsigned pattern, bool report)
{
    bt51_slot_t* slots = malloc((n ? n : 1) * sizeof(*slots));
    bt51_slot_t* again = malloc((n ? n : 1) * sizeof(*again));
    uint16_t* w = malloc((n ? n : 1) * sizeof(*w));
    CHECK(slots && again && w);
    for (size_t i = 0; i < n; ++i) w[i] = weight(i, n, pattern);
    for (unsigned p = 0; p < 4; ++p) {
        CHECK(bt53_assign(slots, n, dist, "balanced_ordinal", 42));
        const clock_t start = clock();
        if (p < 2) CHECK(bt53_assign(slots, n, dist, p == 1 ? "load_aware" : "balanced_ordinal", 42));
        else CHECK(bt53_assign_weighted(slots, w, n, p == 2 ? BT53_WEIGHTED_GREEDY : BT53_WEIGHTED_LOCALITY));
        const clock_t stop = clock();
        double assignment_us = start == (clock_t)-1 || stop == (clock_t)-1 ? -1.0 :
            (double)(stop - start) * 1e6 / CLOCKS_PER_SEC;
        assign(again, w, n, dist, p);
        for (size_t i = 0; i < n; ++i) {
            uint32_t period = !strcmp(dist,"full") ? 1u : !strcmp(dist,"low") ? 30u :
                i%20 == 0 ? 1u : i%20 < 4 ? 2u : i%20 < 10 ? 6u : 30u;
            CHECK(slots[i].period == period && slots[i].period == again[i].period);
            CHECK(slots[i].phase == again[i].phase);
        }
        if (p == 3) {
            uint32_t ordinal[31] = {0}, rotation[31] = {0};
            for (size_t i = 0; i < n; ++i) {
                uint32_t period = slots[i].period;
                uint32_t j = ordinal[period]++ % (period * BT53_WEIGHTED_ROUNDS);
                if (!j) rotation[period] = slots[i].phase;
                CHECK(slots[i].phase == (j + rotation[period]) % period);
            }
        }
        uint64_t loads[30]; size_t counts[30];
        cycle(slots, w, n, loads, counts, true);
        uint64_t min = UINT64_MAX, max = 0;
        for (size_t f = 0; f < 30; ++f) {
            if (loads[f] < min) min = loads[f];
            if (loads[f] > max) max = loads[f];
        }
        if (pattern == 0 && p == 2) CHECK(max - min <= 1);
        if (report) {
            for (size_t f = 0; f < 30; ++f)
                printf("%zu,%s,%u,%u,%zu,%zu,%llu,%.3f\n", n, dist, pattern, p, f, counts[f], (unsigned long long)loads[f], assignment_us);
        }
    }
    free(w); free(again); free(slots);
}

int main(int argc, char** argv)
{
    const char* dist[] = {"mixed", "full", "low"};
    if (argc == 2 && !strcmp(argv[1], "--report")) {
        puts("population,distribution,pattern,policy,frame,due,weighted_load,assignment_cpu_us");
        const size_t sizes[] = {1000,10000,100000,100002};
        for (size_t i = 0; i < 4; ++i)
            for (size_t d = 0; d < 3; ++d)
                for (unsigned w = 0; w < 4; ++w) check_case(sizes[i], dist[d], w, true);
        return 0;
    }
    CHECK(argc == 1);
    size_t cases = 0;
    for (size_t n = 0; n <= 257; ++n)
        for (size_t d = 0; d < 3; ++d)
            for (unsigned w = 0; w < 6; ++w) { check_case(n, dist[d], w, false); cases += 4; }
    bt51_slot_t slots[] = {{2,1},{7,3}};
    uint16_t w[] = {1,1};
    CHECK(!bt53_assign_weighted(slots,w,2,BT53_WEIGHTED_GREEDY));
    CHECK(slots[0].phase == 1 && slots[1].phase == 3);
    slots[1].period = 6; w[1] = 0;
    CHECK(!bt53_assign_weighted(slots,w,2,BT53_WEIGHTED_LOCALITY));
    CHECK(slots[0].phase == 1 && slots[1].phase == 3);
    CHECK(!bt53_assign_weighted(NULL,w,1,BT53_WEIGHTED_GREEDY));
    CHECK(!bt53_assign_weighted(slots,NULL,1,BT53_WEIGHTED_GREEDY));
    CHECK(!bt53_assign_weighted(slots,w,1,(bt53_weighted_policy_t)99));
    CHECK(bt53_assign_weighted(NULL,NULL,0,BT53_WEIGHTED_LOCALITY));
    printf("BT11P.5.3b.1: %zu weighted cycle cases: PASS\n", cases);
    return 0;
}
