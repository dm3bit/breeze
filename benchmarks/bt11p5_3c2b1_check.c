// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery_refined.h"

static bt53_recovery_refinement_t refinement;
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
                bt53_recovery_refined_t grouped;
                bt53_recovery_t s;
                bt53_recovery_state_t state[SMALL];
                bt53_recovery_candidate_t scratch[SMALL];
                size_t due[SMALL], expected[SMALL], strict_due[SMALL];
                oracle_t o = {0}; bt51_schedule_t strict;
                size_t actual[SMALL];
                CHECK(bt53_recovery_refined_init(&grouped, slots, late, n, refinement));
                CHECK(bt53_recovery_init(&s, slots, late, n, state, scratch, SMALL));
                CHECK(bt51_init(&strict, slots, n));
                uint64_t frame = mode == 4 ? 13 : 0;
                for (unsigned step = 0; step < 80; ++step) {
                    size_t budget = mode == 0 ? 0 : mode == 1 ? 1 : mode == 2 ? n / 3 :
                        mode == 3 ? SIZE_MAX : (size_t)(step * 11u % (n + 1));
                    bt53_recovery_stats_t r;
                    CHECK(bt53_recovery_collect(&s, frame, budget, due, SMALL, &r));
                    equal(r, oracle(&o, slots, late, n, frame, budget, expected));
                    bt53_recovery_stats_t g;
                    CHECK(bt53_recovery_refined_collect(&grouped, frame, budget, actual, SMALL, &g));
                    equal(r, g);
                    CHECK(!memcmp(due, actual, r.executed * sizeof(*due)));
                    CHECK(grouped.base.heap_count == r.deferred);
                    bool seen[SMALL] = {0};
                    for (size_t j = 0; j < grouped.base.heap_count; ++j) {
                        size_t i = grouped.base.heap[j];
                        CHECK(i < n && grouped.base.pending[i] && !seen[i]);
                        seen[i] = true;
                    }
                    for (size_t i = 0; i < n; ++i) {
                        CHECK((grouped.base.pending[i] != 0) == o.pending[i]);
                        CHECK(seen[i] == o.pending[i]);
                        if (seen[i]) CHECK(grouped.base.oldest[i] == o.oldest[i]);
                    }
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
                bt53_recovery_refined_destroy(&grouped);
            }
        }
    }
    return comparisons;
}

static void compare_sequence(const bt51_slot_t* slots, const uint32_t* late, size_t n,
    const uint64_t* frames, const size_t* budgets, size_t steps)
{
    bt53_recovery_t ref;
    bt53_recovery_refined_t g;
    bt53_recovery_state_t state[SMALL];
    bt53_recovery_candidate_t scratch[SMALL];
    size_t expected[SMALL] = {0}, actual[SMALL] = {0};
    CHECK(n <= SMALL);
    CHECK(bt53_recovery_init(&ref, slots, late, n, state, scratch, SMALL));
    CHECK(bt53_recovery_refined_init(&g, slots, late, n, refinement));
    for (size_t j = 0; j < steps; ++j) {
        bt53_recovery_stats_t a, b;
        CHECK(bt53_recovery_collect(&ref, frames[j], budgets[j], expected, SMALL, &a));
        CHECK(bt53_recovery_refined_collect(&g, frames[j], budgets[j], actual, SMALL, &b));
        equal(a,b);
        CHECK(!memcmp(expected, actual, a.executed * sizeof(*actual)));
        CHECK(g.base.heap_count == a.deferred);
        for (size_t i = 0; i < n; ++i) {
            CHECK((g.base.pending[i] != 0) == state[i].pending);
            if (state[i].pending) CHECK(g.base.oldest[i] == state[i].oldest);
        }
        /* Rejected collection must not touch output, stats, or logical state. */
        size_t saved[SMALL]; memcpy(saved, actual, sizeof(saved));
        CHECK(!bt53_recovery_refined_collect(&g, frames[j], SIZE_MAX, actual, SMALL, &b));
        if (frames[j]) CHECK(!bt53_recovery_refined_collect(&g, frames[j]-1, 0, actual, SMALL, &b));
        equal(a,b); CHECK(!memcmp(saved,actual,sizeof(saved)));
        CHECK(g.base.arrivals.last_frame == frames[j] && g.base.heap_count == a.deferred);
        if (frames[j] < UINT64_MAX) {
            if (n) CHECK(!bt53_recovery_refined_collect(&g, frames[j]+1, 0, actual, n-1, &b));
            if (n) CHECK(!bt53_recovery_refined_collect(&g, frames[j]+1, 0, NULL, SMALL, &b));
            CHECK(!bt53_recovery_refined_collect(&g, frames[j]+1, 0, actual, SMALL, NULL));
            equal(a,b); CHECK(!memcmp(saved,actual,sizeof(saved)));
            CHECK(g.base.arrivals.last_frame == frames[j] && g.base.heap_count == a.deferred);
        }
    }
    bt53_recovery_refined_destroy(&g);
    bt53_recovery_refined_destroy(&g);
}

static void boundaries(void)
{
    bt51_slot_t slots[] = {{1,0}, {6,2}, {UINT32_MAX,UINT32_MAX-1}};
    uint32_t late[] = {0,3,UINT32_MAX};
    uint64_t frames[] = {2,5,UINT64_MAX-1,UINT64_MAX};
    size_t budgets[] = {0,0,0,0};
    compare_sequence(slots,late,3,frames,budgets,4);
    compare_sequence(NULL,NULL,0,frames,budgets,4);
    /* Distinct deadlines beyond UINT64_MAX, ties, and terminal drain. */
    bt51_slot_t near[] = {{1,0},{1,0},{1,0},{1,0},{1,0},{1,0}};
    uint32_t limits[] = {10,5,6,5,0,1};
    uint64_t end[] = {UINT64_MAX-5,UINT64_MAX-4,UINT64_MAX-3,UINT64_MAX-2,UINT64_MAX-1,UINT64_MAX};
    size_t caps[] = {6,0,3,1,0,0};
    compare_sequence(near,limits,6,end,caps,6);
    bt53_recovery_refined_t g = {0};
    CHECK(!bt53_recovery_refined_init(&g,slots,late,3,(bt53_recovery_refinement_t)99));
    bt51_slot_t invalid = {0,0};
    CHECK(!bt53_recovery_refined_init(&g,&invalid,late,1, refinement));
    invalid = (bt51_slot_t){2,2};
    CHECK(!bt53_recovery_refined_init(&g,&invalid,late,1, refinement));
    CHECK(!bt53_recovery_refined_init(&g,slots,NULL,3, refinement));
    CHECK(!bt53_recovery_refined_init(&g,NULL,late,3, refinement));
    CHECK(!bt53_recovery_refined_init(NULL,slots,late,3, refinement));
    CHECK(bt53_recovery_refined_init(&g,NULL,NULL,0, refinement));
    bt53_recovery_stats_t r;
    CHECK(bt53_recovery_refined_collect(&g,UINT64_MAX,0,NULL,0,&r) && !r.executed);
    bt53_recovery_refined_destroy(&g);
}

static void report(void)
{
    const size_t n = 100000;
    bt51_slot_t* slots = malloc(n * sizeof(*slots)); uint32_t* late = malloc(n * sizeof(*late));
    bt53_recovery_state_t* state = malloc(n * sizeof(*state));
    bt53_recovery_candidate_t* scratch = malloc(n * sizeof(*scratch));
    size_t* due = malloc(n * sizeof(*due));
    size_t* actual = malloc(n * sizeof(*actual));
    CHECK(slots && late && state && scratch && due && actual);
    CHECK(bt53_assign(slots, n, "mixed", "balanced_ordinal", 42));
    for (size_t i = 0; i < n; ++i) late[i] = slots[i].period == 1 ? 0 : slots[i].period == 2 ? 1 : slots[i].period == 6 ? 3 : 10;

    const size_t budgets[] = {19167,25000,40000,100000};
    for (size_t b = 0; b < sizeof(budgets)/sizeof(*budgets); ++b) {
        bt53_recovery_t s; bt51_schedule_t ref;
        bt53_recovery_refined_t g;
        CHECK(bt53_recovery_refined_init(&g,slots,late,n, refinement));
        CHECK(bt53_recovery_init(&s, slots, late, n, state, scratch, n));
        CHECK(bt51_init(&ref, slots, n));
        uint64_t frame = 0;
        for (unsigned step = 0; step < 90; ++step) {
            size_t k; bt53_recovery_stats_t r;
            CHECK(bt51_collect(&ref, frame, due, n, &k));
            CHECK(bt53_recovery_collect(&s, frame, budgets[b], due, n, &r));
            bt53_recovery_stats_t other;
            CHECK(bt53_recovery_refined_collect(&g,frame,budgets[b],actual,n,&other));
            equal(r,other);
            CHECK(!memcmp(due,actual,r.executed*sizeof(*due)));
            CHECK(g.base.heap_count == r.deferred);
            for (size_t i = 0; i < n; ++i) {
                CHECK((g.base.pending[i] != 0) == state[i].pending);
                if (state[i].pending) CHECK(g.base.oldest[i] == state[i].oldest);
            }
            CHECK(r.executed <= budgets[b] || r.executed == r.mandatory);
            for (size_t j = 1; j < r.executed; ++j) CHECK(due[j-1] < due[j]);
            for (size_t w = 0; w < g.word_count; ++w) CHECK(!g.selected[w]);
            frame += step == 29 ? 5u : step == 59 ? 31u : 1u;
        }
        bt53_recovery_refined_destroy(&g);
    }
    free(actual); free(due); free(scratch); free(state); free(late); free(slots);
    puts("360 large-population recovery collections: exact equivalence PASS");
}

int main(int argc, char** argv)
{
    (void)argv;
    CHECK(argc == 1);
    for (unsigned m = 0; m < 3; ++m) {
        refinement = (bt53_recovery_refinement_t)m;
        boundaries();
        printf("BT11P.5.3c.2b.1 mode %u: %zu differential collections and boundary cases: PASS\n", m, differential());
        report();
    }
    return 0;
}
