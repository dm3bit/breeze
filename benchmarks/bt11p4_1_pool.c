// SPDX-License-Identifier: MIT
#include "bt11p4_1_pool.h"
#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdlib.h>

typedef struct {
    pthread_t thread;
    struct bt41_pool* pool;
    size_t begin, end;
    uint64_t result;
} worker_t;
struct bt41_pool {
    pthread_mutex_t mutex;
    pthread_cond_t dispatch, completion;
    size_t generation, remaining, created, workers;
    bool stopping;
    bt41_range_fn fn;
    void* context;
    worker_t* slots;
};
static void require(int error)
{
    if (error) abort();
}
static void* worker_main(void* arg)
{
    worker_t* w = arg;
    bt41_pool_t* p = w->pool;
    size_t seen = 0;
    require(pthread_mutex_lock(&p->mutex));
    for (;;) {
        while (!p->stopping && seen == p->generation)
            require(pthread_cond_wait(&p->dispatch, &p->mutex));
        if (p->stopping) break;
        seen = p->generation;
        require(pthread_mutex_unlock(&p->mutex));
        const uint64_t result = p->fn(p->context, w->begin, w->end);
        require(pthread_mutex_lock(&p->mutex));
        w->result = result;
        if (--p->remaining == 0) require(pthread_cond_signal(&p->completion));
    }
    require(pthread_mutex_unlock(&p->mutex));
    return NULL;
}
void bt41_pool_destroy(bt41_pool_t* p)
{
    if (!p) return;
    require(pthread_mutex_lock(&p->mutex));
    p->stopping = true;
    require(pthread_cond_broadcast(&p->dispatch));
    require(pthread_mutex_unlock(&p->mutex));
    for (size_t i = 0; i < p->created; ++i) require(pthread_join(p->slots[i].thread, NULL));
    require(pthread_cond_destroy(&p->completion));
    require(pthread_cond_destroy(&p->dispatch));
    require(pthread_mutex_destroy(&p->mutex));
    free(p->slots);
    free(p);
}
bt41_pool_t* bt41_pool_create(size_t count, size_t workers, const int* cpus,
    bt41_range_fn fn, void* context)
{
    if (!count || !workers || workers > CPU_SETSIZE || !cpus || !fn) return NULL;
    for (size_t i = 0; i < workers; ++i) {
        if (cpus[i] < 0 || cpus[i] >= CPU_SETSIZE) return NULL;
        for (size_t j = 0; j < i; ++j) if (cpus[i] == cpus[j]) return NULL;
    }
    bt41_pool_t* p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->slots = calloc(workers, sizeof(*p->slots));
    if (!p->slots) goto fail_alloc;
    if (pthread_mutex_init(&p->mutex, NULL)) goto fail_alloc;
    if (pthread_cond_init(&p->dispatch, NULL)) goto fail_mutex;
    if (pthread_cond_init(&p->completion, NULL)) goto fail_dispatch;
    p->workers = workers;
    p->fn = fn;
    p->context = context;
    size_t begin = 0;
    for (size_t i = 0; i < workers; ++i) {
        worker_t* w = &p->slots[i];
        w->pool = p;
        w->begin = begin;
        begin += count / workers + (size_t)(i < count % workers);
        w->end = begin;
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
    bt41_pool_destroy(p);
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
uint64_t bt41_pool_dispatch(bt41_pool_t* p)
{
    require(pthread_mutex_lock(&p->mutex));
    p->remaining = p->workers;
    ++p->generation;
    require(pthread_cond_broadcast(&p->dispatch));
    while (p->remaining) require(pthread_cond_wait(&p->completion, &p->mutex));
    uint64_t sum = 0;
    for (size_t i = 0; i < p->workers; ++i) sum += p->slots[i].result;
    require(pthread_mutex_unlock(&p->mutex));
    return sum;
}
