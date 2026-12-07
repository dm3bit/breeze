// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p5_2_schedule.h"
#include "bt11p5_3_phase.h"
#include "bt11p5_3_weighted.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>

/* Guard is the first member: existing callbacks retain their context layout. */
typedef struct {
    guard_t guard;
    uint64_t work_digest, calls, iterations;
    uint16_t weight;
    unsigned rounds;
} weighted_guard_t;

static bool work(void* context, const void* parameters)
{
    (void)parameters;
    weighted_guard_t* g = context;
    uint64_t x = g->work_digest;
    const unsigned n = g->rounds * g->weight;
    for (unsigned j = 0; j < n; ++j) {
        x ^= x >> 27;
        x *= UINT64_C(0x3c79ac492ba7b653);
        x ^= x >> 33;
    }
    g->work_digest = x;
    ++g->calls;
    g->iterations += n;
    return true;
}

/* A reactive wrapper invokes the synthetic callback once per evaluation.
 * The guard subtree and all its original callbacks are unchanged. */
static breeze_tree_t* weighted_tree(void)
{
    breeze_builder_t* b = breeze_builder_create();
    if (!b) return NULL;
    breeze_builder_sequence(b, BREEZE_COMPOSITE_REACTIVE);
    breeze_builder_condition(b, work, NULL);
    breeze_builder_selector(b, BREEZE_COMPOSITE_REACTIVE);
    build_retreat(b, false);
    build_combat(b, false);
    build_search(b, false);
    build_patrol(b, false);
    build_idle(b, false);
    breeze_builder_end(b);
    breeze_builder_end(b);
    breeze_tree_t* tree = breeze_builder_build(b);
    breeze_builder_destroy(b);
    return tree;
}

static uint16_t weight(size_t i, size_t n, const char* pattern)
{
    if (!strcmp(pattern, "varied")) return (uint16_t)(1u << ((i * 17u + i / 7u) % 4u));
    if (!strcmp(pattern, "phase_correlated")) return i % 30 == 0 ? 8 : 1;
    if (!strcmp(pattern, "clustered")) return i < n / 4 ? 8 : 1;
    if (!strcmp(pattern, "uniform1")) return 1;
    if (!strcmp(pattern, "uniform2")) return 2;
    if (!strcmp(pattern, "uniform4")) return 4;
    if (!strcmp(pattern, "uniform8")) return 8;
    abort();
}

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
static uint64_t checksum(const weighted_guard_t* guards, size_t count)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < count; ++i) {
        const guard_t* g = &guards[i].guard;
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
    if (argc != 11) return 1;
    const char* pattern = argv[9];
    const char* intensity = argv[10];
    const unsigned rounds = !strcmp(intensity, "control") ? 0u :
        !strcmp(intensity, "moderate") ? 16u : !strcmp(intensity, "heavy") ? 64u : UINT32_MAX;
    if (rounds == UINT32_MAX) return 1;
    const uint64_t seed = number(argv[8], UINT32_MAX);
    const size_t count = number(argv[1], 1000000);
    const size_t frames = number(argv[2], 65000);
    const size_t warmup = !strcmp(argv[3], "0") ? 0 : number(argv[3], 65000);
    const char* distribution = argv[4];
    const bool reference = !strcmp(argv[6], "reference");
    const bool direct = !strcmp(argv[6], "grouped_direct");
    const bool ordered = !strcmp(argv[6], "grouped_ordered");
    if ((!reference && !direct && !ordered) ||
        (strcmp(distribution, "mixed") && strcmp(distribution, "full") && strcmp(distribution, "low")) ||
        strcmp(argv[5], "consecutive")) return 1; /* Consecutive only. */
    breeze_tree_t* tree = weighted_tree();
    if (!tree) abort();
    size_t alignment = breeze_instance_get_storage_alignment(tree);
    size_t required = breeze_instance_get_storage_size(tree);
    if (!alignment || alignment > 64 || 64 % alignment || !required) abort();
    size_t stride = (required + alignment - 1) / alignment * alignment;
    if (stride > (SIZE_MAX - 63u) / count) abort();
    unsigned char* backing = aligned_alloc(64, (count * stride + 63u) & ~(size_t)63u);
    weighted_guard_t* guards = calloc(count, sizeof(*guards));
    bt51_slot_t* slots = calloc(count, sizeof(*slots));
    size_t* due = calloc(count, sizeof(*due));
    uint64_t* samples = calloc(frames, sizeof(*samples));
    size_t* counts = calloc(frames, sizeof(*counts));
    if (!backing || !guards || !slots || !due || !samples || !counts) abort();
    const bool greedy = !strcmp(argv[7], "weighted_greedy");
    const bool locality = !strcmp(argv[7], "weighted_locality");
    uint16_t* weights = calloc(count, sizeof(*weights));
    if (!weights) abort();
    for (size_t i = 0; i < count; ++i) weights[i] = weight(i, count, pattern);
    const uint64_t phase_start = now_ns();
    if (!bt53_assign(slots, count, distribution, greedy || locality ? "balanced_ordinal" : argv[7], seed)) abort();
    if ((greedy || locality) && !bt53_assign_weighted(slots, weights, count,
        greedy ? BT53_WEIGHTED_GREEDY : BT53_WEIGHTED_LOCALITY)) abort();
    uint64_t phase_ns = now_ns() - phase_start;
    size_t histogram[30] = {0};
    uint64_t weighted_hist[30] = {0};
    uint64_t* weighted_samples = calloc(frames, sizeof(*weighted_samples));
    if (!weighted_samples) abort();
    uint64_t phase_hash = 0;
    for (size_t i = 0; i < count; ++i) {
        phase_hash = mix(mix(phase_hash, slots[i].period), slots[i].phase);
        for (uint32_t f = slots[i].phase; f < 30; f += slots[i].period) {
            ++histogram[f];
            weighted_hist[f] += weights[i];
        }
        guards[i].weight = weights[i];
        guards[i].rounds = rounds;
        guards[i].work_digest = (uint64_t)i + 1;
        guards[i].guard.time = (double)(i%128u)*.25;
        guards[i].guard.chance_sample = i%2 ? UINT32_MAX : 0;
        guards[i].guard.wait_sample = (uint32_t)i * UINT32_C(2654435761);
        if (!breeze_instance_init(tree, &guards[i], backing+i*stride, stride)) abort();
    }
    bt51_schedule_t schedule = {0};
    bt52_schedule_t grouped = {0};
    if (reference && !bt51_init(&schedule, slots, count)) abort();
    if ((direct || ordered) && !bt52_init(&grouped, slots, count)) abort();
    free(weights);
    uint64_t evaluations = 0, status_hash = 0, order_hash = 0;
    size_t min_due = count, max_due = 0;
    for (size_t step = 0; step < warmup + frames; ++step) {
        const uint64_t frame = step;
        size_t n = 0;
        uint64_t weighted_due = 0;
        uint64_t sum = 0, sequence = UINT64_C(14695981039346656037);
        const uint64_t start = now_ns();
        if (reference) {
            if (!bt51_collect(&schedule, frame, due, count, &n)) abort();
        } else if (!bt52_collect(&grouped, frame, due, count, &n,
                   direct ? BT52_DIRECT : BT52_ORDERED_SMALL)) abort();
        for (size_t j = 0; j < n; ++j) {
            size_t i = due[j];
            if (i >= count) abort();
            sample(&guards[i].guard, frame, i);
            weighted_due += guards[i].weight;
            breeze_status_t status;
            if (breeze_tick((breeze_instance_t*)(backing+i*stride), &status) != BREEZE_ERROR_NONE || guards[i].guard.lifecycle_error) abort();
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
        weighted_samples[step-warmup] = weighted_due;
        if (weighted_due != weighted_hist[frame % 30]) abort();
        if (n != histogram[frame % 30]) abort();
        if (n < min_due) min_due = n;
        if (n > max_due) max_due = n;
        evaluations += n;
    }
    uint64_t work_hash = 0, total_calls = 0, total_iterations = 0;
    for (size_t i = 0; i < count; ++i) {
        const uint64_t end = warmup + frames - 1;
        const uint64_t expected = end < slots[i].phase ? 0 :
            1 + (end - slots[i].phase) / slots[i].period;
        if (guards[i].calls != expected || guards[i].iterations != expected * rounds * guards[i].weight) abort();
        work_hash = mix(mix(work_hash, guards[i].work_digest), guards[i].calls);
        total_calls += guards[i].calls;
        total_iterations += guards[i].iterations;
    }
    const uint64_t before = checksum(guards, count);
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy((breeze_instance_t*)(backing+i*stride));
        if (guards[i].guard.lifecycle_error) abort();
        for (size_t k = 0; k < ACTION_COUNT; ++k) if (guards[i].guard.active[k]) abort();
    }
    printf("%zu,%zu,%" PRIu64 ",%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
        stride, sizeof(*guards), evaluations, min_due, max_due, status_hash, order_hash,
        before, checksum(guards,count));
    printf("%" PRIu64 ",%" PRIu64 "\n", phase_ns, phase_hash);
    for (size_t f = 0; f < 30; ++f) printf("%zu%s", histogram[f], f == 29 ? "\n" : ",");
    for (size_t f = 0; f < 30; ++f) printf("%" PRIu64 "%s", weighted_hist[f], f == 29 ? "\n" : ",");
    printf("%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%u\n", work_hash, total_calls, total_iterations, rounds);
    for (size_t i = 0; i < frames; ++i) printf("%" PRIu64 ",%zu,%" PRIu64 "\n", samples[i], counts[i], weighted_samples[i]);
    free(weighted_samples);
    free(counts);
    breeze_tree_destroy(tree);
    bt52_destroy(&grouped);
    free(samples); free(due); free(slots); free(guards); free(backing);
    return 0;
}
