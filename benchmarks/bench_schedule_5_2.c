// SPDX-License-Identifier: MIT
#include "bt11p5_2_schedule.h"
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

static void fill(bt51_slot_t* slots, size_t count, const char* distribution)
{
    const uint32_t periods[] = {1, 2, 6, 30};
    size_t ordinal[4] = {0};
    for (size_t i = 0; i < count; ++i) {
        size_t g = i%20 == 0 ? 0 : i%20 < 4 ? 1 : i%20 < 10 ? 2 : 3;
        if (!strcmp(distribution, "full")) g = 0;
        if (!strcmp(distribution, "low")) g = 3;
        slots[i] = (bt51_slot_t){periods[g], (uint32_t)(ordinal[g]++ % periods[g])};
    }
}

int main(int argc, char** argv)
{
    CHECK(argc == 7);
    const size_t count = (size_t)strtoull(argv[1], NULL, 10);
    const size_t frames = (size_t)strtoull(argv[2], NULL, 10);
    const size_t warmup = (size_t)strtoull(argv[3], NULL, 10);
    CHECK(count > 0 && count <= 1000000 && frames > 0 && frames <= 65000 && warmup <= 65000);
    const char* distribution = argv[4];
    CHECK(!strcmp(distribution,"mixed") || !strcmp(distribution,"full") || !strcmp(distribution,"low"));
    const bool skipped = !strcmp(argv[5], "skipped");
    CHECK(skipped || !strcmp(argv[5], "consecutive"));
    const bool reference = !strcmp(argv[6], "reference");
    const bool direct = !strcmp(argv[6], "grouped_direct");
    const bool fast = !strcmp(argv[6], "grouped_ordered_fast");
    const bool small = !strcmp(argv[6], "grouped_ordered_small");
    CHECK(reference || direct || fast || small || !strcmp(argv[6], "grouped_ordered"));
    const bt52_order_t order = direct ? BT52_DIRECT : fast ? BT52_ORDERED_FAST :
        small ? BT52_ORDERED_SMALL : BT52_ORDERED;
    bt51_slot_t* slots = malloc(count * sizeof(*slots));
    size_t* due = malloc(count * sizeof(*due));
    uint64_t* samples = malloc(frames * sizeof(*samples));
    CHECK(slots && due && samples);
    fill(slots, count, distribution);
    bt51_schedule_t ref = {0};
    bt52_schedule_t grouped = {0};
    const uint64_t begin = now_ns();
    CHECK(reference ? bt51_init(&ref, slots, count) : bt52_init(&grouped, slots, count));
    const uint64_t construction = now_ns() - begin;
    const size_t persistent = reference ? sizeof(ref) + count*sizeof(*slots) : sizeof(grouped) +
        grouped.group_count*sizeof(*grouped.groups) + grouped.bucket_count*(sizeof(*grouped.buckets)+sizeof(*grouped.heap)) + count*sizeof(*grouped.indices);
    // Explicit allocations in unchanged constructor; excludes libc qsort scratch.
    const size_t temporary = reference ? 0 : count * 3 * sizeof(uint32_t);
    if (!reference) { free(slots); slots = NULL; }
    memset(due, 0, count*sizeof(*due));
    uint64_t frame = 0, evaluations = 0, hash = 0, order_hash = 0;
    size_t min_due = count, max_due = 0;
    for (size_t i = 0; i < warmup + frames; ++i) {
        if (i) frame += skipped && i%5 == 0 ? 31u : skipped && i%3 == 0 ? 3u : 1u;
        size_t n = 0;
        const uint64_t start = now_ns();
        CHECK(reference ? bt51_collect(&ref, frame, due, count, &n) :
            bt52_collect(&grouped, frame, due, count, &n, order));
        const uint64_t elapsed = now_ns() - start;
        // Consume every result outside the measured interval. Canonical set digest
        // and ordered digest are checked against the independent reference run.
        uint64_t sum = 0, ordered = 0;
        for (size_t j = 0; j < n; ++j) {
            CHECK(due[j] < count);
            sum += mix((uint64_t)due[j]);
            ordered = ordered * UINT64_C(1099511628211) + mix((uint64_t)due[j]);
        }
        if (i < warmup) continue;
        samples[i-warmup] = elapsed;
        hash = mix(hash ^ sum ^ mix(frame) ^ mix(n));
        order_hash = mix(order_hash ^ ordered ^ mix(frame));
        evaluations += n;
        if (n < min_due) min_due = n;
        if (n > max_due) max_due = n;
    }
    printf("%" PRIu64 ",%zu,%zu,%zu,%zu,%zu,%zu,%" PRIu64 ",%zu,%zu,%" PRIu64 ",%" PRIu64 "\n",
        construction,persistent,temporary,count*sizeof(*due),count*sizeof(bt51_slot_t),
        grouped.group_count,grouped.bucket_count,evaluations,min_due,max_due,hash,order_hash);
    for (size_t i = 0; i < frames; ++i) printf("%" PRIu64 "\n", samples[i]);
    bt52_destroy(&grouped);
    free(slots); free(due); free(samples);
    return 0;
}
