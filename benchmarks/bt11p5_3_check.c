// SPDX-License-Identifier: MIT
#include "bt11p5_3_phase.h"
#include "bt11p5_2_schedule.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "check failed at %d: %s\n", __LINE__, #x); abort(); } } while (0)

int main(void)
{
    const char* distributions[] = {"mixed", "full", "low"};
    const char* policies[] = {"synchronized", "randomized", "balanced_ordinal", "load_aware"};
    bt51_slot_t slots[257], again[257];
    size_t due[257], ordered[257];
    size_t cases = 0;
    for (size_t n = 0; n <= 257; ++n) {
        for (size_t d = 0; d < 3; ++d) {
            for (size_t p = 0; p < 4; ++p) {
                CHECK(bt53_assign(slots, n, distributions[d], policies[p], 42));
                CHECK(bt53_assign(again, n, distributions[d], policies[p], 42));
                size_t ordinal[31] = {0}, histogram[30] = {0};
                size_t expected_total = 0;
                for (size_t i = 0; i < n; ++i) {
                    uint32_t period = d == 1 ? 1u : d == 2 ? 30u :
                        i%20 == 0 ? 1u : i%20 < 4 ? 2u : i%20 < 10 ? 6u : 30u;
                    CHECK(slots[i].period == period && slots[i].phase < period);
                    CHECK(slots[i].period == again[i].period && slots[i].phase == again[i].phase);
                    if (p == 0) CHECK(slots[i].phase == 0);
                    if (p == 2) CHECK(slots[i].phase == ordinal[period]++ % period);
                    expected_total += 30u/period;
                }
                bt51_schedule_t ref = {0};
                bt52_schedule_t grouped = {0};
                CHECK(bt51_init(&ref, slots, n));
                CHECK(bt52_init(&grouped, slots, n));
                size_t total = 0, lo = n, hi = 0;
                for (uint64_t f = 0; f < 30; ++f) {
                    size_t a = 0, b = 0, expected = 0;
                    CHECK(bt51_collect(&ref, f, due, n, &a));
                    CHECK(bt52_collect(&grouped, f, ordered, n, &b, BT52_ORDERED_SMALL));
                    for (size_t i = 0; i < n; ++i) {
                        if (f % slots[i].period == slots[i].phase) {
                            CHECK(expected < a && due[expected] == i);
                            CHECK(expected < b && ordered[expected] == i);
                            ++expected;
                        }
                    }
                    CHECK(a == expected && b == expected);
                    histogram[f] = a;
                    total += a;
                    if (a < lo) lo = a;
                    if (a > hi) hi = a;
                }
                CHECK(total == expected_total);
                if (p == 3) CHECK(hi - lo <= 1);
                if (p == 0) CHECK(histogram[0] == n);
                bt52_destroy(&grouped);
                ++cases;
            }
        }
    }
    CHECK(bt53_assign(NULL, 0, "mixed", "load_aware", 0));
    CHECK(!bt53_assign(NULL, 1, "mixed", "load_aware", 0));
    CHECK(!bt53_assign(slots, 1, "invalid", "load_aware", 0));
    CHECK(!bt53_assign(slots, 1, "mixed", "invalid", 0));
    CHECK(bt53_assign(slots, 257, "low", "randomized", 42));
    CHECK(bt53_assign(again, 257, "low", "randomized", 43));
    bool differs = false;
    for (size_t i = 0; i < 257; ++i) if (slots[i].phase != again[i].phase) differs = true;
    CHECK(differs);
    printf("BT11P.5.3a: %zu phase assignment / full cycle cases: PASS\n", cases);
    return 0;
}
