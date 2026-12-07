// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery.h"
#include "bt11p5_3_phase.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); abort(); } } while (0)
#define SMALL 32u

/* Independent oracle: simulate every nominal frame, then repeatedly select
 * optional work by an absolute deadline. Used only on small frame numbers. */
typedef struct {
    bool pending[SMALL];
    uint64_t oldest[SMALL];
    uint64_t next;
} oracle_t;

static bt53_recovery_stats_t oracle(oracle_t* o, const bt51_slot_t* slots,
    const uint32_t* late, size_t n, uint64_t frame, size_t budget, size_t* due)
{
    bt53_recovery_stats_t r = {0};
    bool arrived[SMALL] = {0}, selected[SMALL] = {0};
    for (uint64_t f = o->next; f <= frame; ++f) {
        for (size_t i = 0; i < n; ++i) {
            if (f % slots[i].period != slots[i].phase) continue;
            if (!arrived[i]) {
                ++r.arrivals;
                if (o->pending[i]) ++r.coalesced;
                arrived[i] = true;
            }
            if (!o->pending[i]) { o->pending[i] = true; o->oldest[i] = f; }
        }
    }
    o->next = frame + 1;
    size_t chosen = 0;
    for (size_t i = 0; i < n; ++i) {
        if (o->pending[i] && o->oldest[i] + late[i] <= frame) {
            selected[i] = true; ++chosen; ++r.mandatory;
        }
    }
    while (chosen < budget) {
        size_t best = n;
        for (size_t i = 0; i < n; ++i) {
            if (!o->pending[i] || selected[i]) continue;
            if (best == n || o->oldest[i] + late[i] < o->oldest[best] + late[best] ||
                (o->oldest[i] + late[i] == o->oldest[best] + late[best] &&
                 o->oldest[i] < o->oldest[best])) best = i;
        }
        if (best == n) break;
        selected[best] = true; ++chosen;
    }
    for (size_t i = 0; i < n; ++i) {
        if (!o->pending[i]) continue;
        if (!selected[i]) { ++r.deferred; continue; }
        due[r.executed++] = i;
        const uint64_t age = frame - o->oldest[i];
        if (age > late[i]) ++r.violations;
        if (age > r.max_age) r.max_age = age;
        o->pending[i] = false;
    }
    if (r.executed > budget) r.budget_excess = r.executed - budget;
    return r;
}

static void equal(bt53_recovery_stats_t a, bt53_recovery_stats_t b)
{
    CHECK(a.arrivals == b.arrivals && a.coalesced == b.coalesced &&
        a.mandatory == b.mandatory && a.executed == b.executed &&
        a.deferred == b.deferred && a.budget_excess == b.budget_excess &&
        a.violations == b.violations && a.max_age == b.max_age);
}

static size_t differential(void)
{
    size_t comparisons = 0;
    for (size_t n = 0; n <= SMALL; ++n) {
        for (unsigned fixture = 0; fixture < 12; ++fixture) {
            bt51_slot_t slots[SMALL]; uint32_t late[SMALL];
            for (size_t i = 0; i < n; ++i) {
                uint32_t p = (uint32_t)(1 + (i * 7 + fixture * 3) % 11);
                slots[i] = (bt51_slot_t){p, (uint32_t)((i * 13 + fixture) % p)};
                late[i] = fixture % 4 == 0 ? 0 : (uint32_t)((i * 5 + fixture) % 17);
            }
            for (unsigned mode = 0; mode < 5; ++mode) {
                bt53_recovery_t s;
                bt53_recovery_state_t state[SMALL];
                bt53_recovery_candidate_t scratch[SMALL];
                size_t due[SMALL], expected[SMALL], strict_due[SMALL];
                oracle_t o = {0}; bt51_schedule_t strict;
                CHECK(bt53_recovery_init(&s, slots, late, n, state, scratch, SMALL));
                CHECK(bt51_init(&strict, slots, n));
                uint64_t frame = mode == 4 ? 13 : 0;
                for (unsigned step = 0; step < 80; ++step) {
                    size_t budget = mode == 0 ? 0 : mode == 1 ? 1 : mode == 2 ? n / 3 :
                        mode == 3 ? SIZE_MAX : (size_t)(step * 11u % (n + 1));
                    bt53_recovery_stats_t r;
                    CHECK(bt53_recovery_collect(&s, frame, budget, due, SMALL, &r));
                    equal(r, oracle(&o, slots, late, n, frame, budget, expected));
                    CHECK(!memcmp(due, expected, r.executed * sizeof(*due)));
                    size_t k;
                    CHECK(bt51_collect(&strict, frame, strict_due, SMALL, &k));
                    if (fixture % 4 == 0 || mode == 3) {
                        CHECK(k == r.executed && !memcmp(due, strict_due, k * sizeof(*due)));
                    }
                    for (size_t i = 0; i < n; ++i) {
                        CHECK(state[i].pending == o.pending[i]);
                        if (state[i].pending) {
                            CHECK(state[i].oldest == o.oldest[i]);
                            CHECK(frame - state[i].oldest < late[i]);
                        }
                    }
                    if (mode < 3) CHECK(r.executed <= budget || r.executed == r.mandatory);
                    ++comparisons;
                    frame += mode == 4 ? (step % 7 == 0 ? 31u : 3u) : 1u;
                }
            }
        }
    }
    return comparisons;
}

static void boundaries(void)
{
    bt51_slot_t slots[] = {{1,0}, {6,2}, {UINT32_MAX,UINT32_MAX-1}};
    uint32_t late[] = {0,3,UINT32_MAX};
    bt53_recovery_t s;
    bt53_recovery_state_t state[3]; bt53_recovery_candidate_t scratch[3];
    size_t due[3] = {99,99,99}; bt53_recovery_stats_t r;
    CHECK(!bt53_recovery_init(&s, slots, late, 3, state, scratch, 2));
    CHECK(!bt53_recovery_init(&s, slots, NULL, 3, state, scratch, 3));
    bt51_slot_t invalid = {0,0};
    CHECK(!bt53_recovery_init(&s, &invalid, late, 1, state, scratch, 3));
    invalid = (bt51_slot_t){2,2};
    CHECK(!bt53_recovery_init(&s, &invalid, late, 1, state, scratch, 3));
    CHECK(bt53_recovery_init(&s, slots, late, 3, state, scratch, 3));
    CHECK(bt53_recovery_collect(&s, 2, 0, due, 3, &r));
    CHECK(r.executed == 1 && r.mandatory == 1 && r.deferred == 1 && r.violations == 1);
    CHECK(due[0] == 0 && state[1].oldest == 2);
    bt53_recovery_stats_t saved = r;
    size_t saved_due[3]; memcpy(saved_due, due, sizeof(due));
    CHECK(!bt53_recovery_collect(&s, 2, 3, due, 3, &r));
    CHECK(!bt53_recovery_collect(&s, 1, 3, due, 3, &r));
    CHECK(!bt53_recovery_collect(&s, 3, 3, due, 2, &r));
    CHECK(!bt53_recovery_collect(&s, 3, 3, NULL, 3, &r));
    CHECK(!bt53_recovery_collect(&s, 3, 3, due, 3, NULL));
    equal(r,saved); CHECK(!memcmp(due,saved_due,sizeof(due)) && s.last_frame == 2);
    CHECK(state[1].pending && state[1].oldest == 2);
    CHECK(bt53_recovery_collect(&s, 5, 0, due, 3, &r));
    CHECK(r.executed == 2 && r.mandatory == 2 && r.violations == 1 && r.max_age == 3);
    CHECK(bt53_recovery_collect(&s, UINT64_MAX-1, 0, due, 3, &r));
    CHECK(r.executed == 3 && r.violations == 3 && r.max_age == UINT64_MAX-7);
    CHECK(bt53_recovery_collect(&s, UINT64_MAX, 0, due, 3, &r));
    CHECK(r.executed == 1 && due[0] == 0 && r.deferred == 0 && r.violations == 0);
    CHECK(!bt53_recovery_collect(&s, UINT64_MAX, 0, due, 3, &r));
    /* Pending across a second nominal deadline must retain oldest age. */
    bt51_slot_t p = {2,0}; uint32_t tolerance = 5;
    CHECK(bt53_recovery_init(&s, &p, &tolerance, 1, state, scratch, 3));
    CHECK(bt53_recovery_collect(&s, 0, 0, due, 3, &r) && r.deferred == 1);
    CHECK(bt53_recovery_collect(&s, 4, 0, due, 3, &r) && r.coalesced == 1 && state[0].oldest == 0);
    CHECK(bt53_recovery_collect(&s, 5, 0, due, 3, &r) && r.executed == 1 && r.max_age == 5 && r.violations == 0);
    CHECK(bt53_recovery_collect(&s, 6, 1, due, 3, &r) && r.executed == 1 && r.max_age == 0);
    /* Near the absolute upper boundary, age comparison must not saturate early. */
    p = (bt51_slot_t){1,0}; tolerance = 5;
    CHECK(bt53_recovery_init(&s, &p, &tolerance, 1, state, scratch, 3));
    CHECK(bt53_recovery_collect(&s, UINT64_MAX-2, 1, due, 3, &r) && r.violations == 1);
    CHECK(bt53_recovery_collect(&s, UINT64_MAX-1, 0, due, 3, &r) && r.deferred == 1);
    CHECK(bt53_recovery_collect(&s, UINT64_MAX, 0, due, 3, &r) && r.executed == 1 && r.max_age == 1 && r.violations == 0);
    CHECK(bt53_recovery_init(&s, NULL, NULL, 0, NULL, NULL, 0));
    CHECK(bt53_recovery_collect(&s, UINT64_MAX, 0, NULL, 0, &r) && r.executed == 0);
}

static void report(void)
{
    const size_t n = 100000;
    bt51_slot_t* slots = malloc(n * sizeof(*slots)); uint32_t* late = malloc(n * sizeof(*late));
    bt53_recovery_state_t* state = malloc(n * sizeof(*state));
    bt53_recovery_candidate_t* scratch = malloc(n * sizeof(*scratch));
    size_t* due = malloc(n * sizeof(*due));
    CHECK(slots && late && state && scratch && due);
    CHECK(bt53_assign(slots, n, "mixed", "balanced_ordinal", 42));
    for (size_t i = 0; i < n; ++i) late[i] = slots[i].period == 1 ? 0 : slots[i].period == 2 ? 1 : slots[i].period == 6 ? 3 : 10;
    puts("budget,step,frame,strict_due,arrivals,coalesced,mandatory,executed,deferred,budget_excess,violations,max_age");
    const size_t budgets[] = {19167,25000,40000,100000};
    for (size_t b = 0; b < sizeof(budgets)/sizeof(*budgets); ++b) {
        bt53_recovery_t s; bt51_schedule_t ref;
        CHECK(bt53_recovery_init(&s, slots, late, n, state, scratch, n));
        CHECK(bt51_init(&ref, slots, n));
        uint64_t frame = 0;
        for (unsigned step = 0; step < 90; ++step) {
            size_t k; bt53_recovery_stats_t r;
            CHECK(bt51_collect(&ref, frame, due, n, &k));
            CHECK(bt53_recovery_collect(&s, frame, budgets[b], due, n, &r));
            CHECK(r.executed <= budgets[b] || r.executed == r.mandatory);
            for (size_t j = 1; j < r.executed; ++j) CHECK(due[j-1] < due[j]);
            printf("%zu,%u,%llu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%llu\n",budgets[b],step,
                (unsigned long long)frame,k,r.arrivals,r.coalesced,r.mandatory,r.executed,r.deferred,r.budget_excess,r.violations,(unsigned long long)r.max_age);
            frame += step == 29 ? 5u : step == 59 ? 31u : 1u;
        }
    }
    free(due); free(scratch); free(state); free(late); free(slots);
}

int main(int argc, char** argv)
{
    if (argc == 2 && !strcmp(argv[1], "--report")) { report(); return 0; }
    CHECK(argc == 1);
    boundaries();
    printf("BT11P.5.3c.1: %zu differential collections and boundary cases: PASS\n", differential());
    return 0;
}
