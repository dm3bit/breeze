// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p5_2_schedule.h"
#include "bt11p5_3_phase.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>

static uint64_t now_ns(void)
{
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t)) abort();
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static size_t number(const char* s, size_t max)
{
    char* end;
    errno = 0;
    unsigned long long n = strtoull(s, &end, 10);
    if (errno || end == s || *end || !n || n > max) exit(EXIT_FAILURE);
    return (size_t)n;
}
static uint64_t mix(uint64_t h, uint64_t x)
{
    return (h ^ x) * UINT64_C(1099511628211);
}
/* Absolute simulation time. Input transitions sampled on due ticks only;
 * remembered is a latched synthetic event, detected across skipped ticks.
 * No replay of missed evaluations. */
static void sample(guard_t* g, uint64_t frame, size_t i)
{
    const uint64_t q = frame + i % 128u;
    const uint64_t old = (uint64_t)(g->time * 4.0);
    /* Accelerated synthetic time: 0.25 seconds per scheduler frame. */
    g->time = (double)q * .25;
    unsigned phase = (unsigned)(q % 128u);
    g->visible = phase >= 32u && phase < 80u;
    g->critical = phase >= 56u && phase < 64u;
    if (q >= 80u && (old < 80u || (q - 80u)/128u > (old - 80u)/128u)) {
        g->remembered = true;
        g->ticks[SEARCH] = 0;
    }
    g->blocked = phase < 4u;
    g->animation_done = phase % 4u == 0u;
}
static uint64_t checksum(const guard_t* guards, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        const guard_t* g = &guards[i];
        h = mix(h, (uint64_t)(g->time*4.0));
        h = mix(h, g->critical); h = mix(h, g->visible); h = mix(h, g->remembered);
        h = mix(h, g->blocked); h = mix(h, g->animation_done);
        h = mix(h, g->chance_draws); h = mix(h, g->wait_draws); h = mix(h, g->lifecycle_error);
        for (size_t k = 0; k < ACTION_COUNT; ++k) {
            h = mix(h, g->enters[k]); h = mix(h, g->ticks[k]); h = mix(h, g->exits[k]);
            h = mix(h, g->aborts[k]); h = mix(h, g->active[k]);
        }
    }
    return h;
}
int main(int argc, char** argv)
{
    if (argc != 9) return 1;
    const uint64_t seed = number(argv[8], UINT32_MAX);
    const size_t count = number(argv[1], 1000000);
    const size_t frames = number(argv[2], 65000);
    const size_t warmup = !strcmp(argv[3], "0") ? 0 : number(argv[3], 65000);
    const char* distribution = argv[4];
    const bool skipped = !strcmp(argv[5], "skipped");
    const bool full = !strcmp(argv[6], "full");
    const bool reference = !strcmp(argv[6], "reference");
    const bool direct = !strcmp(argv[6], "grouped_direct");
    const bool ordered = !strcmp(argv[6], "grouped_ordered");
    if ((!full && !reference && !direct && !ordered) ||
        (strcmp(distribution, "mixed") && strcmp(distribution, "full") && strcmp(distribution, "low")) ||
        (!skipped && strcmp(argv[5], "consecutive"))) return 1;
    breeze_tree_t* tree = create_tree(false);
    if (!tree) abort();
    size_t alignment = breeze_instance_get_storage_alignment(tree);
    size_t required = breeze_instance_get_storage_size(tree);
    if (!alignment || alignment > 64 || 64 % alignment || !required) abort();
    size_t stride = (required + alignment - 1) / alignment * alignment;
    if (stride > (SIZE_MAX - 63u) / count) abort();
    unsigned char* backing = aligned_alloc(64, (count * stride + 63u) & ~(size_t)63u);
    guard_t* guards = calloc(count, sizeof(*guards));
    bt51_slot_t* slots = calloc(count, sizeof(*slots));
    size_t* due = calloc(count, sizeof(*due));
    uint64_t* samples = calloc(frames, sizeof(*samples));
    size_t* counts = calloc(frames, sizeof(*counts));
    if (!backing || !guards || !slots || !due || !samples || !counts) abort();
    uint64_t phase_start = now_ns();
    if (!bt53_assign(slots, count, distribution, argv[7], seed)) abort();
    uint64_t phase_ns = now_ns() - phase_start;
    size_t histogram[30] = {0};
    uint64_t phase_hash = 0;
    for (size_t i = 0; i < count; ++i) {
        phase_hash = mix(mix(phase_hash, slots[i].period), slots[i].phase);
        for (uint32_t f = slots[i].phase; f < 30; f += slots[i].period) ++histogram[f];
        guards[i].time = (double)(i%128u)*.25;
        guards[i].chance_sample = i%2 ? UINT32_MAX : 0;
        guards[i].wait_sample = (uint32_t)i * UINT32_C(2654435761);
        if (!breeze_instance_init(tree, &guards[i], backing+i*stride, stride)) abort();
    }
    bt51_schedule_t schedule = {0};
    bt52_schedule_t grouped = {0};
    if (reference && !bt51_init(&schedule, slots, count)) abort();
    if ((direct || ordered) && !bt52_init(&grouped, slots, count)) abort();
    if (!reference) { free(slots); slots = NULL; }
    if (full) { free(due); due = NULL; }
    uint64_t evaluations = 0, status_hash = 0, order_hash = 0;
    size_t min_due = count, max_due = 0;
    uint64_t frame = 0;
    for (size_t step = 0; step < warmup + frames; ++step) {
        if (step) frame += skipped && step%5 == 0 ? 31u : skipped && step%3 == 0 ? 3u : 1u;
        size_t n = 0;
        uint64_t sum = 0, sequence = UINT64_C(14695981039346656037);
        const uint64_t start = now_ns();
        if (full) n = count;
        else if (reference) {
            if (!bt51_collect(&schedule, frame, due, count, &n)) abort();
        } else if (!bt52_collect(&grouped, frame, due, count, &n,
                   direct ? BT52_DIRECT : BT52_ORDERED_SMALL)) abort();
        for (size_t j = 0; j < n; ++j) {
            size_t i = full ? j : due[j];
            if (i >= count) abort();
            sample(&guards[i], frame, i);
            breeze_status_t status;
            if (breeze_tick((breeze_instance_t*)(backing+i*stride), &status) != BREEZE_ERROR_NONE || guards[i].lifecycle_error) abort();
            /* Same work in every mode; sum is independent of traversal order. */
            uint64_t x = mix(mix(UINT64_C(14695981039346656037), i), (uint64_t)status);
            x ^= x >> 30; x *= UINT64_C(0xbf58476d1ce4e5b9);
            x ^= x >> 27; x *= UINT64_C(0x94d049bb133111eb);
            sum += x ^ (x >> 31);
            sequence = mix(sequence, x);
        }
        const uint64_t elapsed = now_ns() - start;
        /* Include warmup in correctness digests, not latency or counts. */
        status_hash = mix(mix(mix(status_hash, frame), n), sum);
        order_hash = mix(order_hash, sequence);
        if (step < warmup) continue;
        samples[step-warmup] = elapsed;
        counts[step-warmup] = n;
        if (!skipped && !full && n != histogram[frame % 30]) abort();
        if (n < min_due) min_due = n;
        if (n > max_due) max_due = n;
        evaluations += n;
    }
    const uint64_t before = checksum(guards, count);
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy((breeze_instance_t*)(backing+i*stride));
        if (guards[i].lifecycle_error) abort();
        for (size_t k = 0; k < ACTION_COUNT; ++k) if (guards[i].active[k]) abort();
    }
    printf("%zu,%zu,%" PRIu64 ",%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
        stride, sizeof(*guards), evaluations, min_due, max_due, status_hash, order_hash,
        before, checksum(guards,count));
    printf("%" PRIu64 ",%" PRIu64 "\n", phase_ns, phase_hash);
    for (size_t f = 0; f < 30; ++f) printf("%zu%s", histogram[f], f == 29 ? "\n" : ",");
    for (size_t i = 0; i < frames; ++i) printf("%" PRIu64 ",%zu\n", samples[i], counts[i]);
    free(counts);
    breeze_tree_destroy(tree);
    bt52_destroy(&grouped);
    free(samples); free(due); free(slots); free(guards); free(backing);
    return 0;
}
