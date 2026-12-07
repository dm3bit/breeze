// SPDX-License-Identifier: MIT
#include "bt11p4_4_pool.h"
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <time.h>
#include <inttypes.h>

typedef struct {
    pthread_t thread;
    struct bt44_pool* pool;
    size_t begin, end;
    uint64_t result;
    uint64_t agents, jobs, elapsed, finish_lag;
    uint64_t finished;
} worker_t;
struct bt44_pool {
    pthread_mutex_t mutex;
    pthread_cond_t dispatch, completion;
    size_t generation, remaining, created, workers;
    bool stopping, profile, participate;
    size_t count, block, blocks;
    _Atomic size_t next;
    bt44_range_fn fn;
    void* context;
    worker_t* slots;
};
static void require(int error)
{
    if (error) abort();
}
static uint64_t now(void)
{
    struct timespec t;
    require(clock_gettime(CLOCK_MONOTONIC, &t));
    return (uint64_t)t.tv_sec * UINT64_C(1000000000) + (uint64_t)t.tv_nsec;
}
static uint64_t execute(worker_t* w)
{
    bt44_pool_t* p = w->pool;
    uint64_t result = 0, agents = 0, jobs = 0;
    const uint64_t start = p->profile ? now() : 0;
    if (p->block) {
        for (;;) {
            const size_t id = atomic_fetch_add_explicit(&p->next, 1, memory_order_relaxed);
            if (id >= p->blocks) break;
            const size_t begin = id * p->block;
            const size_t len = p->count - begin < p->block ? p->count - begin : p->block;
            result += p->fn(p->context, begin, begin + len);
            agents += len;
            ++jobs;
        }
    } else {
        result = p->fn(p->context, w->begin, w->end);
        agents = w->end - w->begin;
        jobs = agents != 0;
    }
    if (p->profile) {
        w->finished = now();
        w->elapsed += w->finished - start;
        w->agents += agents;
        w->jobs += jobs;
    }
    return result;
}
static void* worker_main(void* arg)
{
    worker_t* w = arg;
    bt44_pool_t* p = w->pool;
    size_t seen = 0;
    require(pthread_mutex_lock(&p->mutex));
    for (;;) {
        while (!p->stopping && seen == p->generation)
            require(pthread_cond_wait(&p->dispatch, &p->mutex));
        if (p->stopping) break;
        seen = p->generation;
        require(pthread_mutex_unlock(&p->mutex));
        const uint64_t result = execute(w);
        require(pthread_mutex_lock(&p->mutex));
        w->result = result;
        if (--p->remaining == 0) require(pthread_cond_signal(&p->completion));
    }
    require(pthread_mutex_unlock(&p->mutex));
    return NULL;
}
void bt44_pool_destroy(bt44_pool_t* p)
{
    if (!p) return;
    require(pthread_mutex_lock(&p->mutex));
    p->stopping = true;
    require(pthread_cond_broadcast(&p->dispatch));
    require(pthread_mutex_unlock(&p->mutex));
    for (size_t i = 0; i < p->created; ++i) require(pthread_join(p->slots[i + (size_t)p->participate].thread, NULL));
    require(pthread_cond_destroy(&p->completion));
    require(pthread_cond_destroy(&p->dispatch));
    require(pthread_mutex_destroy(&p->mutex));
    free(p->slots);
    free(p);
}
bt44_pool_t* bt44_pool_create(size_t count, size_t workers, const int* cpus,
    bt44_range_fn fn, void* context, const unsigned* weights, size_t block, bool profile, bool participate)
{
    if (count > 1000000 || block > 1000000 || (weights && block)) return NULL;
    uint64_t weight_sum = 0, prefix = 0;
    if (!count || !workers || workers > CPU_SETSIZE || !cpus || !fn) return NULL;
    for (size_t i = 0; i < workers; ++i) {
        if (cpus[i] < 0 || cpus[i] >= CPU_SETSIZE) return NULL;
        for (size_t j = 0; j < i; ++j) if (cpus[i] == cpus[j]) return NULL;
    }
    if (weights) for (size_t i = 0; i < workers; ++i) {
        if (!weights[i] || weights[i] > 10000) return NULL;
        weight_sum += weights[i];
    }
    bt44_pool_t* p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->slots = calloc(workers, sizeof(*p->slots));
    if (!p->slots) goto fail_alloc;
    if (pthread_mutex_init(&p->mutex, NULL)) goto fail_alloc;
    if (pthread_cond_init(&p->dispatch, NULL)) goto fail_mutex;
    if (pthread_cond_init(&p->completion, NULL)) goto fail_dispatch;
    p->workers = workers;
    p->participate = participate;
    p->count = count; p->block = block; p->profile = profile;
    p->blocks = block ? count / block + (count % block != 0) : 0;
    atomic_init(&p->next, 0);
    p->fn = fn;
    p->context = context;
    size_t begin = 0;
    for (size_t i = 0; i < workers; ++i) {
        worker_t* w = &p->slots[i];
        w->pool = p;
        w->begin = begin;
        if (weights) {
            prefix += weights[i];
            begin = (size_t)(((uint64_t)count * prefix) / weight_sum);
        } else begin += count / workers + (size_t)(i < count % workers);
        w->end = begin;
        if (participate && i == 0) continue;
        pthread_attr_t attr;
        if (pthread_attr_init(&attr)) goto fail_threads;
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET((size_t)cpus[i], &set);
        int err = pthread_attr_setaffinity_np(&attr, sizeof(set), &set);
        if (!err) err = pthread_create(&w->thread, &attr, worker_main, w);
        require(pthread_attr_destroy(&attr));
        if (err) goto fail_threads;
        ++p->created;
    }
    return p;
fail_threads:
    bt44_pool_destroy(p);
    return NULL;
fail_dispatch:
    require(pthread_cond_destroy(&p->dispatch));
fail_mutex:
    require(pthread_mutex_destroy(&p->mutex));
fail_alloc:
    free(p->slots);
    free(p);
    return NULL;
}
uint64_t bt44_pool_dispatch(bt44_pool_t* p)
{
    require(pthread_mutex_lock(&p->mutex));
    atomic_store_explicit(&p->next, 0, memory_order_relaxed);
    p->remaining = p->workers;
    ++p->generation;
    require(pthread_cond_broadcast(&p->dispatch));
    if (p->participate) {
        require(pthread_mutex_unlock(&p->mutex));
        const uint64_t result = execute(&p->slots[0]);
        require(pthread_mutex_lock(&p->mutex));
        p->slots[0].result = result;
        --p->remaining;
    }
    while (p->remaining) require(pthread_cond_wait(&p->completion, &p->mutex));
    if (p->profile) {
        uint64_t latest = 0;
        for (size_t i = 0; i < p->workers; ++i)
            if (p->slots[i].finished > latest) latest = p->slots[i].finished;
        for (size_t i = 0; i < p->workers; ++i)
            p->slots[i].finish_lag += latest - p->slots[i].finished;
    }
    uint64_t sum = 0;
    for (size_t i = 0; i < p->workers; ++i) sum += p->slots[i].result;
    require(pthread_mutex_unlock(&p->mutex));
    return sum;
}

/* Coordinator only, between synchronous dispatches. */
void bt44_pool_clear_stats(bt44_pool_t* p)
{
    for (size_t i = 0; i < p->workers; ++i) {
        worker_t* w = &p->slots[i];
        w->agents = w->jobs = w->elapsed = w->finish_lag = 0;
    }
}
void bt44_pool_report(bt44_pool_t* p, FILE* out)
{
    if (!p->profile) return;
    for (size_t i = 0; i < p->workers; ++i) {
        const worker_t* w = &p->slots[i];
        fprintf(out, "worker,%zu,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 "\n", i, w->agents, w->jobs, w->elapsed, w->finish_lag);
    }
}
