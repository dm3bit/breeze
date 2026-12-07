// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p5_1_schedule.h"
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
    if (argc != 4) return 1;
    const size_t count = number(argv[1], 1000000);
    const size_t frames = number(argv[2], 65000);
    const bool full = !strcmp(argv[3], "full");
    const bool oracle = !strcmp(argv[3], "oracle");
    if (!full && !oracle && strcmp(argv[3], "lod")) return 1;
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
    if (!backing || !guards || !slots || !due) abort();
    size_t ordinal[4] = {0};
    const uint32_t periods[] = {1, 2, 6, 30};
    for (size_t i = 0; i < count; ++i) {
        size_t group = i%20 == 0 ? 0 : i%20 < 4 ? 1 : i%20 < 10 ? 2 : 3;
        slots[i].period = full ? 1 : periods[group];
        slots[i].phase = (uint32_t)(ordinal[group]++ % slots[i].period);
        guards[i].time = (double)(i%128u)*.25;
        guards[i].chance_sample = i%2 ? UINT32_MAX : 0;
        guards[i].wait_sample = (uint32_t)i * UINT32_C(2654435761);
        if (!breeze_instance_init(tree, &guards[i], backing+i*stride, stride)) abort();
    }
    bt51_schedule_t schedule;
    if (!bt51_init(&schedule, slots, count)) abort();
    uint64_t evaluations = 0, status_hash = UINT64_C(14695981039346656037);
    size_t min_due = count, max_due = 0;
    const uint64_t start = now_ns();
    for (uint64_t frame = 0; frame < frames; ++frame) {
        size_t n = 0;
        if (oracle) {
            for (size_t i = 0; i < count; ++i)
                if (frame % slots[i].period == slots[i].phase) due[n++] = i;
        } else if (full) {
            n = count;
        } else if (!bt51_collect(&schedule, frame, due, count, &n)) abort();
        if (n < min_due) min_due = n;
        if (n > max_due) max_due = n;
        evaluations += n;
        for (size_t j = 0; j < n; ++j) {
            size_t i = full ? j : due[j];
            sample(&guards[i], frame, i);
            breeze_status_t status;
            if (breeze_tick((breeze_instance_t*)(backing+i*stride), &status) != BREEZE_ERROR_NONE || guards[i].lifecycle_error) abort();
            status_hash = mix(mix(status_hash, i), (uint64_t)status);
        }
    }
    const uint64_t elapsed = now_ns() - start;
    const uint64_t before = checksum(guards, count);
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy((breeze_instance_t*)(backing+i*stride));
        if (guards[i].lifecycle_error) abort();
        for (size_t k = 0; k < ACTION_COUNT; ++k) if (guards[i].active[k]) abort();
    }
    printf("%s,%zu,%zu,%zu,%zu,%" PRIu64 ",%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n", argv[3],count,frames,stride,sizeof(*guards),evaluations,min_due,max_due,elapsed,status_hash,before,checksum(guards,count));
    breeze_tree_destroy(tree);
    free(due); free(slots); free(guards); free(backing);
    return 0;
}
