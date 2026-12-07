// SPDX-License-Identifier: MIT
#include "bt11p3c_model.h"
#include "bt11p2c.h"
#ifdef BT45_SPLIT
#include "bt11p3e2b_storage.h"
#else
#include "bt11p3a_storage.h"
#endif
#include "bt11p4_4_pool.h"
#include <errno.h>
#include <inttypes.h>
#include <string.h>
#include <time.h>
#include <sched.h>
static size_t count, stride;
static guard_t* guards;
static unsigned char* backing;
#ifdef BT45_SPLIT
static unsigned char* cold;
#endif
static guard_t* guard_at(size_t i) { return &guards[i]; }
static void update_guard(guard_t* g)
{
    g->time += .25;
    unsigned phase=(unsigned)((uint64_t)(g->time*4.0)%128u);
    g->visible=phase>=32u && phase<80u;
    g->critical=phase>=56u && phase<64u;
    if (phase==80u) { g->remembered=true; g->ticks[SEARCH]=0; }
    g->blocked=phase<4u;
    g->animation_done=(phase%4u)==0u;
}
static uint64_t visit_range(void* context, size_t begin, size_t end)
{
    (void)context;
    uint64_t sum = 0;
    for (size_t j = begin, offset = begin * stride; j < end; ++j, offset += stride) {
        guard_t* g = &guards[j];
        update_guard(g);
        breeze_status_t status = BREEZE_FAILURE;
        if (bt11p2d_tick((bt11p2d_instance_t*)(backing + offset), &status) != BREEZE_ERROR_NONE ||
            g->lifecycle_error || (status != BREEZE_RUNNING && status != BREEZE_SUCCESS)) abort();
        sum += status == BREEZE_SUCCESS;
    }
    return sum;
}
static uint64_t empty_range(void* context, size_t begin, size_t end)
{
    (void)context; (void)begin; (void)end;
    return 0;
}
static uint64_t mix(uint64_t hash,uint64_t value)
{
    return (hash^value)*UINT64_C(1099511628211);
}
static uint64_t application_checksum(void)
{
    uint64_t hash=UINT64_C(14695981039346656037);
    for(size_t i=0;i<count;++i) {
        const guard_t* g=guard_at(i);
        hash=mix(hash,(uint64_t)(g->time*4.0));
        hash=mix(hash,g->critical); hash=mix(hash,g->visible);
        hash=mix(hash,g->remembered); hash=mix(hash,g->blocked); hash=mix(hash,g->animation_done);
        hash=mix(hash,g->chance_sample); hash=mix(hash,g->wait_sample);
        hash=mix(hash,g->chance_draws); hash=mix(hash,g->wait_draws);
        hash=mix(hash,g->lifecycle_error);
        for(size_t k=0;k<ACTION_COUNT;++k) {
            hash=mix(hash,g->enters[k]); hash=mix(hash,g->ticks[k]);
            hash=mix(hash,g->exits[k]); hash=mix(hash,g->aborts[k]); hash=mix(hash,g->active[k]);
        }
    }
    return hash;
}
static uint64_t now_ns(clockid_t clock)
{
    struct timespec t;
    if (clock_gettime(clock,&t)) abort();
    return (uint64_t)t.tv_sec*UINT64_C(1000000000)+(uint64_t)t.tv_nsec;
}
static size_t number(const char* s, size_t max)
{
    char* end; errno=0; unsigned long long v=strtoull(s,&end,10);
    if (errno || end==s || *end || !v || v>max) exit(EXIT_FAILURE);
    return (size_t)v;
}
int main(int argc, char** argv)
{
    if (argc < 5) { fprintf(stderr, "usage: %s count sweeps serial|pool cpu [cpu...]\n", argv[0]); return 1; }
    count = number(argv[1], 1000000);
    const size_t sweeps = number(argv[2], 65000);
    const bool serial = !strcmp(argv[3], "serial");
    if (!serial && strcmp(argv[3], "pool")) return 1;
    const size_t workers = (size_t)(argc - 4);
    if (workers > CPU_SETSIZE || (serial && workers != 1)) return 1;
    int cpus[CPU_SETSIZE];
    cpu_set_t allowed, coordinator;
    if (sched_getaffinity(0, sizeof(allowed), &allowed)) return 1;
    for (size_t i = 0; i < workers; ++i) {
        char* end; errno = 0;
        long v = strtol(argv[i + 4], &end, 10);
        if (errno || end == argv[i + 4] || *end || v < 0 || v >= CPU_SETSIZE || !CPU_ISSET((size_t)v, &allowed)) return 1;
        cpus[i] = (int)v;
        for (size_t j = 0; j < i; ++j) if (cpus[j] == cpus[i]) return 1;
    }
    CPU_ZERO(&coordinator); CPU_SET((size_t)cpus[0], &coordinator);
    if (sched_setaffinity(0, sizeof(coordinator), &coordinator)) return 1;
    const bool participate = getenv("BREEZE_PARTICIPATE") && !strcmp(getenv("BREEZE_PARTICIPATE"), "1");
    const bool aligned = getenv("BREEZE_ALIGNED") && !strcmp(getenv("BREEZE_ALIGNED"), "1");
    const bool empty = getenv("BREEZE_EMPTY") && !strcmp(getenv("BREEZE_EMPTY"), "1");
    if (empty) {
        if (serial) return 1;
        bt44_pool_t* pool = bt44_pool_create(1, workers, cpus, empty_range, NULL, NULL, 0, false, participate);
        if (!pool) abort();
        for (size_t i = 0; i < 256; ++i) (void)bt44_pool_dispatch(pool);
        const uint64_t cpu_start = now_ns(CLOCK_PROCESS_CPUTIME_ID);
        const uint64_t start = now_ns(CLOCK_MONOTONIC);
        for (size_t i = 0; i < sweeps; ++i) if (bt44_pool_dispatch(pool)) abort();
        const uint64_t elapsed = now_ns(CLOCK_MONOTONIC) - start;
        const uint64_t cpu = now_ns(CLOCK_PROCESS_CPUTIME_ID) - cpu_start;
        printf("empty,%zu,%" PRIu64 ",%" PRIu64 "\n", sweeps, elapsed, cpu);
        bt44_pool_destroy(pool);
        return 0;
    }
    breeze_tree_t* tree = bt11p2b_create_tree();
    if (!tree || !bt11p2c_compatible(tree)) abort();
    stride = bt11p2d_instance_size();
    if (stride !=
#ifdef BT45_SPLIT
        152
#else
        192
#endif
        || sizeof(*guards) != 120 || bt11p2d_state_size() != 160) abort();
    if (aligned) {
        backing = aligned_alloc(64, (count * stride + 63u) & ~(size_t)63u);
        guards = aligned_alloc(64, (count * sizeof(*guards) + 63u) & ~(size_t)63u);
        if (guards) memset(guards, 0, count * sizeof(*guards));
    } else {
        backing = malloc(count * stride);
        guards = calloc(count, sizeof(*guards));
    }
    if (!backing || !guards) abort();
#ifdef BT45_SPLIT
    if (bt11p3e2b_cold_size() != 48) abort();
    cold = aligned_alloc(64, (count * 48u + 63u) & ~(size_t)63u);
    if (!cold || (uintptr_t)cold % 64u) abort();
    printf("layout,%zu,48,%zu\n", stride, sizeof(*guards));
#else
    printf("layout,%zu,0,%zu\n", stride, sizeof(*guards));
#endif
    printf("alignment,%zu,%zu\n", (size_t)((uintptr_t)backing % 64u), (size_t)((uintptr_t)guards % 64u));
    const char* phase = getenv("BREEZE_PHASE");
    const bool decorrelated = phase && !strcmp(phase, "decorrelated");
    for (size_t i = 0; i < count; ++i) {
        #ifdef BT45_SPLIT
        if (!bt11p3e2b_init(tree, &guards[i], backing + i * stride, stride, cold + i * 48u, 48)) abort();
#else
        if (!bt11p3a_init(tree, &guards[i], backing + i * stride, stride)) abort();
#endif
        guard_t* g = &guards[i];
        g->time = (double)(decorrelated ? ((uint32_t)i * UINT32_C(2654435761)) >> 25 : i % 128u) * .25;
        g->chance_sample = (i % 2u) ? UINT32_MAX : 0;
        g->wait_sample = (uint32_t)i * UINT32_C(2654435761);
    }
    const char* block_env = getenv("BREEZE_BLOCK");
    const char* weight_env = getenv("BREEZE_WEIGHTS");
    const size_t block = block_env && *block_env ? number(block_env, 1000000) : 0;
    const bool profile = getenv("BREEZE_PROFILE") && !strcmp(getenv("BREEZE_PROFILE"), "1");
    unsigned weights[CPU_SETSIZE];
    if (weight_env && *weight_env) {
        const char* pos = weight_env;
        for (size_t i = 0; i < workers; ++i) {
            char* end; errno = 0;
            unsigned long v = strtoul(pos, &end, 10);
            if (errno || end == pos || !v || v > 10000 || *end != (i+1 == workers ? '\0' : ',')) return 1;
            weights[i] = (unsigned)v;
            pos = end + (i+1 != workers);
        }
    }
    bt44_pool_t* pool = serial ? NULL : bt44_pool_create(count, workers, cpus, visit_range, NULL,
        weight_env && *weight_env ? weights : NULL, block, profile, participate);
    if (!serial && !pool) abort();
    const size_t warmup = 256;
    for (size_t i = 0; i < warmup; ++i) {
        if (pool) (void)bt44_pool_dispatch(pool); else (void)visit_range(NULL, 0, count);
    }
    for (size_t i = 0; i < count; ++i)
        if (!guards[i].wait_draws || !guards[i].ticks[NORMAL] || !guards[i].ticks[RETREAT]) abort();
    if (pool) bt44_pool_clear_stats(pool);
    uint64_t total = 0;
    const uint64_t cpu_start = now_ns(CLOCK_PROCESS_CPUTIME_ID);
    const uint64_t start = now_ns(CLOCK_MONOTONIC);
    for (size_t i = 0; i < sweeps; ++i)
        total += pool ? bt44_pool_dispatch(pool) : visit_range(NULL, 0, count);
    const uint64_t elapsed = now_ns(CLOCK_MONOTONIC) - start;
    const uint64_t cpu = now_ns(CLOCK_PROCESS_CPUTIME_ID) - cpu_start;
    if (pool) bt44_pool_report(pool, stdout);
    bt44_pool_destroy(pool);
    const uint64_t checksum = application_checksum();
    for (size_t i = 0; i < count; ++i) {
        if (bt11p3a_fini((bt11p2d_instance_t*)(backing + i * stride)) != BREEZE_ERROR_NONE || guards[i].lifecycle_error) abort();
        for (size_t k = 0; k < ACTION_COUNT; ++k) if (guards[i].active[k]) abort();
    }
    printf("result,%zu,%zu,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n",
        count, sweeps, warmup, elapsed, cpu, total, checksum, application_checksum());
    breeze_tree_destroy(tree);
    free(backing); free(guards);
#ifdef BT45_SPLIT
    free(cold);
#endif
    return 0;
}
