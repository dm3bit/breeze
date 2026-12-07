// SPDX-License-Identifier: MIT
#include "bt11p5_3_recovery_refined.h"
#include "bt11p5_3_phase.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "check failed: %s\n", #x); exit(1); } } while (0)

static uint64_t now_ns(void)
{
    struct timespec t;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}

static uint64_t mix(uint64_t x)
{
    x += UINT64_C(0x9e3779b97f4a7c15);
    x = (x ^ (x >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    x = (x ^ (x >> 27)) * UINT64_C(0x94d049bb133111eb);
    return x ^ (x >> 31);
}

typedef struct {
    uint64_t frame, elapsed, digest;
    size_t step, gap, budget, previous;
    bool fast;
    bt53_recovery_stats_t stats;
} sample_t;

int main(int argc, char** argv)
{
    CHECK(argc == 7);
    const size_t count = (size_t)strtoull(argv[1], NULL, 10);
    const size_t frames = (size_t)strtoull(argv[2], NULL, 10);
    const size_t warmup = (size_t)strtoull(argv[3], NULL, 10);
    CHECK(count && count <= 1000000 && frames && frames <= 65000 && warmup <= 65000);
    const char* scenario = argv[5];
    const bool short_gap = !strcmp(scenario, "short_gap");
    const bool long_gap = !strcmp(scenario, "long_gap");
    const bool repeated = !strcmp(scenario, "repeated_gaps");
    const bool overload = !strcmp(scenario, "overload");
    const bool unrestricted = !strcmp(scenario, "unrestricted");
    CHECK(short_gap || long_gap || repeated || overload || unrestricted || !strcmp(scenario, "steady"));
    const bool strict = !strcmp(argv[6], "strict_grouped");
    const bool reference = !strcmp(argv[6], "recovery_reference");
    const bool original = !strcmp(argv[6], "recovery_grouped");
    const bool bypass = !strcmp(argv[6], "recovery_bypass");
    const bool bitmap = !strcmp(argv[6], "recovery_bitmap");
    const bool bulk = !strcmp(argv[6], "recovery_bulk");
    CHECK(strict || reference || original || bypass || bitmap || bulk);
    const bool refined_mode = bypass || bitmap || bulk;
    bt51_slot_t* slots = malloc(count * sizeof(*slots));
    uint32_t* late = malloc(count * sizeof(*late));
    size_t* due = malloc(count * sizeof(*due));
    sample_t* samples = calloc(warmup + frames, sizeof(*samples));
    CHECK(slots && late && due && samples);
    CHECK(bt53_assign(slots, count, argv[4], "balanced_ordinal", 42));
    size_t cycle_total = 0, peak = 0;
    size_t histogram[30] = {0};
    for (size_t i = 0; i < count; ++i) {
        const uint32_t p = slots[i].period;
        late[i] = p == 1 ? 0u : p == 2 ? 1u : p == 6 ? 3u : 10u;
        cycle_total += 30u / p;
        for (uint32_t f = slots[i].phase; f < 30; f += p) ++histogram[f];
    }
    for (size_t f = 0; f < 30; ++f) if (histogram[f] > peak) peak = histogram[f];
    // 30% headroom over mean, rounded up and at least the ordinary peak.
    size_t budget = (cycle_total * 13 + 299) / 300;
    if (budget < peak) budget = peak;
    if (budget > count) budget = count;
    if (overload) budget = cycle_total * 3 / 120; // 75% of mean
    if (unrestricted) budget = count;
    bt53_recovery_state_t* state = NULL;
    bt53_recovery_candidate_t* scratch = NULL;
    bt53_recovery_t ref = {0};
    bt53_recovery_grouped_t grouped = {0};
    bt52_schedule_t control = {0};
    bt53_recovery_refined_t refined = {0};
    const uint64_t start = now_ns();
    if (reference) {
        state = malloc(count * sizeof(*state));
        scratch = malloc(count * sizeof(*scratch));
        CHECK(state && scratch);
        CHECK(bt53_recovery_init(&ref, slots, late, count, state, scratch, count));
    } else if (strict) {
        CHECK(bt52_init(&control, slots, count));
    } else if (refined_mode) {
        CHECK(bt53_recovery_refined_init(&refined, slots, late, count, bypass ? BT53_RECOVERY_BYPASS : bitmap ? BT53_RECOVERY_BITMAP : BT53_RECOVERY_BULK));
    } else {
        CHECK(bt53_recovery_grouped_init(&grouped, slots, late, count));
    }
    const uint64_t construction = now_ns() - start;
    const bt52_schedule_t* g = strict ? &control : refined_mode ? &refined.base.arrivals : &grouped.arrivals;
    const size_t arrival_bytes = g->group_count * sizeof(*g->groups) +
        g->bucket_count * (sizeof(*g->buckets) + sizeof(*g->heap)) + g->count * sizeof(*g->indices);
    const size_t borrowed = strict ? 0 : count * (sizeof(*slots) + sizeof(*late));
    const size_t state_bytes = reference ? count * sizeof(*state) : strict ? 0 :
        count * (sizeof(*grouped.oldest) + sizeof(*grouped.pending));
    const size_t workspace = reference ? count * sizeof(*scratch) : strict ? 0 : count * sizeof(*grouped.heap) + refined.word_count * sizeof(*refined.selected);
    const size_t object = reference ? sizeof(ref) : strict ? sizeof(control) : refined_mode ? sizeof(refined) : sizeof(grouped);
    const size_t temporary = reference ? 0 : count * 3 * sizeof(uint32_t);
    printf("%" PRIu64 ",%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", construction,
        object, borrowed, arrival_bytes, state_bytes, workspace, temporary,
        count * sizeof(*due), budget, peak);
    if (strict) { free(slots); slots = NULL; free(late); late = NULL; }
    uint64_t frame = 0;
    size_t previous = 0;
    for (size_t i = 0; i < warmup + frames; ++i) {
        // Warmup is consecutive and unrestricted, so measured scenarios begin clean.
        const size_t k = i < warmup ? 0 : i - warmup;
        size_t gap = i ? 1 : 0;
        if (i >= warmup && k == frames / 4 && i) {
            if (short_gap) gap = 5;
            if (long_gap) gap = 31;
        }
        if (i >= warmup && (repeated || unrestricted) && k % 15 == 5 && i)
            gap = k % 30 == 5 ? 5 : 31;
        frame += gap;
        const size_t limit = i < warmup ? count : budget;
        bt53_recovery_stats_t r = {0};
        const uint64_t t = now_ns();
        if (strict) {
            CHECK(bt52_collect(&control, frame, due, count, &r.executed, BT52_ORDERED_SMALL));
        } else if (reference) {
            CHECK(bt53_recovery_collect(&ref, frame, limit, due, count, &r));
        } else if (refined_mode) {
            CHECK(bt53_recovery_refined_collect(&refined, frame, limit, due, count, &r));
        } else {
            CHECK(bt53_recovery_grouped_collect(&grouped, frame, limit, due, count, &r));
        }
        const uint64_t elapsed = now_ns() - t;
        uint64_t digest = 0;
        for (size_t j = 0; j < r.executed; ++j) {
            CHECK(due[j] < count && (!j || due[j-1] < due[j]));
            digest = digest * UINT64_C(1099511628211) + mix(due[j]);
        }
        if (!strict) {
            CHECK(previous + r.arrivals - r.coalesced == r.executed + r.deferred);
            CHECK(r.executed >= r.mandatory && r.violations <= r.mandatory);
            CHECK(r.budget_excess == (r.executed > limit ? r.executed - limit : 0));
        }
        samples[i] = (sample_t){frame, elapsed, digest, i, gap, limit, previous,
            !strict && !previous && r.arrivals <= limit, r};
        previous = r.deferred;
    }
    // Emit only after timing the entire run. Warmup digests also checked by runner.
    for (size_t i = 0; i < warmup + frames; ++i) {
        const sample_t s = samples[i];
        const bt53_recovery_stats_t r = s.stats;
        printf("%zu,%" PRIu64 ",%zu,%zu,%zu,%u,%" PRIu64 ",%" PRIu64 ",%zu,%zu,%zu,%zu,%zu,%zu,%zu,%" PRIu64 "\n",
            s.step, s.frame, s.gap, s.budget, s.previous, (unsigned)s.fast, s.elapsed, s.digest,
            r.arrivals, r.coalesced, r.mandatory, r.executed, r.deferred, r.budget_excess, r.violations, r.max_age);
    }
    bt53_recovery_refined_destroy(&refined);
    bt52_destroy(&control);
    bt53_recovery_grouped_destroy(&grouped);
    free(state); free(scratch); free(slots); free(late); free(due); free(samples);
    return 0;
}
