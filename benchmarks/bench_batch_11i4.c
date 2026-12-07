// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p4_4_pool.h"
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <errno.h>
#include <sched.h>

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
typedef struct {
    breeze_batch_storage_t view;
    guard_t* guards;
    size_t* indices;
    breeze_batch_result_t* results;
    uint64_t frame;
    bool scalar;
} job_t;

static uint64_t execute(void* context, size_t first, size_t end)
{
    job_t* job = context;
    for (size_t j = first; j < end; ++j) {
        const size_t i = job->indices ? job->indices[j] : j;
        sample(&job->guards[i], job->frame, i);
    }
    if (job->scalar) {
        for (size_t j = first; j < end; ++j) {
            const size_t i = job->indices ? job->indices[j] : j;
            job->results[j].error = breeze_tick((void*)((unsigned char*)job->view.base + i * job->view.stride), &job->results[j].status);
        }
    } else {
        const breeze_error_t e = job->indices
            ? breeze_tick_indexed(&job->view, job->indices + first, end - first, job->results + first)
            : breeze_tick_range(&job->view, first, end - first, job->results + first);
        if (e != BREEZE_ERROR_NONE) abort();
    }
    return 0;
}

int main(int argc, char** argv)
{
    if (argc < 8) return 1;
    const size_t count = number(argv[1], 1000000);
    const size_t frames = number(argv[2], 65000);
    const size_t warmup = !strcmp(argv[3], "0") ? 0 : number(argv[3], 65000);
    const bool sparse = !strcmp(argv[4], "indexed");
    const bool scalar = !strcmp(argv[5], "scalar");
    const bool parallel = !strcmp(argv[5], "parallel");
    const size_t block = number(argv[6], 1000000);
    if ((!sparse && strcmp(argv[4], "dense")) || (!scalar && !parallel && strcmp(argv[5], "batch"))) return 1;
    const size_t workers = (size_t)argc - 7;
    int* cpus = calloc(workers, sizeof(*cpus));
    if (!cpus) abort();
    for (size_t i = 0; i < workers; ++i) {
        char* end;
        long cpu = strtol(argv[i+7], &end, 10);
        if (*end || cpu < 0 || cpu > 1023) return 1;
        cpus[i] = (int)cpu;
    }
    cpu_set_t affinity;
    CPU_ZERO(&affinity);
    CPU_SET((size_t)cpus[0], &affinity);
    if (sched_setaffinity(0, sizeof(affinity), &affinity)) abort();
    breeze_tree_t* tree = create_tree(false);
    const size_t stride = breeze_instance_get_storage_stride(tree);
    const size_t n = sparse ? (count + 4) / 5 : count;
    if (!stride || count > SIZE_MAX / stride) abort();
    job_t job = {.view = {malloc(count * stride), stride, count},
        .guards = calloc(count, sizeof(guard_t)), .results = calloc(n, sizeof(breeze_batch_result_t)), .scalar = scalar};
    if (sparse) job.indices = calloc(n, sizeof(size_t));
    if (!job.view.base || !job.guards || !job.results || (sparse && !job.indices)) abort();
    for (size_t i = 0; i < count; ++i) {
        job.guards[i].time = (double)(i%128u)*.25;
        job.guards[i].chance_sample = i%2 ? UINT32_MAX : 0;
        job.guards[i].wait_sample = (uint32_t)i * UINT32_C(2654435761);
        if (!breeze_instance_init(tree, &job.guards[i], (unsigned char*)job.view.base+i*stride, stride)) abort();
    }
    for (size_t j = 0; sparse && j < n; ++j) job.indices[j] = j*5;
    bt44_pool_t* pool = parallel ? bt44_pool_create(n, workers, cpus, execute, &job, NULL, block, false, true) : NULL;
    if (parallel && !pool) abort();
    uint64_t* samples = calloc(frames, sizeof(*samples));
    if (!samples) abort();
    uint64_t digest = 0;
    for (size_t step = 0; step < warmup + frames; ++step) {
        job.frame = step;
        const uint64_t start = now_ns();
        if (pool) (void)bt44_pool_dispatch(pool);
        else for (size_t first = 0; first < n;) {
            const size_t end = first + (n-first < block ? n-first : block);
            (void)execute(&job, first, end);
            first = end;
        }
        const uint64_t elapsed = now_ns() - start;
        if (step >= warmup) samples[step-warmup] = elapsed;
        for (size_t j = 0; j < n; ++j) {
            const size_t i = sparse ? job.indices[j] : j;
            if (job.results[j].error || job.guards[i].lifecycle_error) abort();
            digest = mix(digest, (uint64_t)job.results[j].status);
        }
    }
    if (pool) bt44_pool_destroy(pool);
    const uint64_t before = checksum(job.guards,count);
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy((void*)((unsigned char*)job.view.base+i*stride));
        if (job.guards[i].lifecycle_error) abort();
        for (size_t k = 0; k < ACTION_COUNT; ++k) if (job.guards[i].active[k]) abort();
    }
    printf("%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n", stride, sizeof(guard_t), n, digest, before, checksum(job.guards,count));
    for (size_t i = 0; i < frames; ++i) printf("%" PRIu64 "\n", samples[i]);
    free(samples); free(job.indices); free(job.results); free(job.guards); free(job.view.base); free(cpus);
    breeze_tree_destroy(tree);
    return 0;
}
