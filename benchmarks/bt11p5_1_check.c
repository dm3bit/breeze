// SPDX-License-Identifier: MIT
#include "bt11p5_1_schedule.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); abort(); } } while (0)
int main(void)
{
    bt51_slot_t slots[257];
    size_t due[257], n = 0;
    bt51_schedule_t s;
    for (size_t i = 0; i < 257; ++i) {
        slots[i].period = (uint32_t)(i % 31 + 1);
        slots[i].phase = (uint32_t)(i % slots[i].period);
    }
    CHECK(bt51_init(&s, slots, 257));
    uint64_t start = 0;
    for (uint64_t f = 0; f < 10000; f += 1 + f % 7) {
        CHECK(bt51_collect(&s, f, due, 257, &n));
        size_t j = 0;
        for (size_t i = 0; i < 257; ++i) {
            bool expected = false;
            for (uint64_t k = start; k <= f; ++k)
                if (k % slots[i].period == slots[i].phase) expected = true;
            if (expected) { CHECK(j < n && due[j] == i); ++j; }
        }
        CHECK(j == n);
        start = f + 1;
        size_t old = n;
        CHECK(!bt51_collect(&s, f, due, 257, &n) && n == old && s.last_frame == f);
        CHECK(!bt51_collect(&s, f + 1, due, 256, &n) && n == old && s.last_frame == f);
    }
    CHECK(bt51_collect(&s, UINT64_MAX, due, 257, &n) && n == 257);
    CHECK(!bt51_collect(&s, 0, due, 257, &n));
    CHECK(bt51_init(&s, NULL, 0));
    CHECK(bt51_collect(&s, 0, NULL, 0, &n) && n == 0);
    const bt51_slot_t bad[] = {{0,0}, {3,3}};
    CHECK(!bt51_init(&s, bad, 1));
    CHECK(!bt51_init(&s, bad + 1, 1));
    CHECK(!bt51_init(&s, NULL, 1));
    CHECK(!bt51_init(NULL, NULL, 0));
    puts("scheduler oracle, capacity, monotonicity, overflow and empty checks: PASS");
    return 0;
}
