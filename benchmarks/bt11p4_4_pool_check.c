// SPDX-License-Identifier: MIT
#include "bt11p4_4_pool.h"
#include <sched.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <stdio.h>
typedef struct { atomic_uint* visits; size_t count; } check_t;
static uint64_t visit(void* context, size_t begin, size_t end)
{
    check_t* c = context;
    if (begin > end || end > c->count) abort();
    for (size_t i = begin; i < end; ++i) atomic_fetch_add_explicit(&c->visits[i], 1, memory_order_relaxed);
    return end - begin;
}
int main(void)
{
    cpu_set_t allowed;
    if (sched_getaffinity(0, sizeof(allowed), &allowed)) abort();
    int cpus[CPU_SETSIZE]; size_t available = 0;
    for (int i = 0; i < CPU_SETSIZE; ++i) if (CPU_ISSET((size_t)i, &allowed)) cpus[available++] = i;
    if (!available) abort();
    const size_t counts[] = {1, 2, 7, 257};
    size_t cases = 0;
    for (size_t w = 1; w <= available && w <= 4; ++w) {
        for (size_t k = 0; k < sizeof(counts)/sizeof(*counts); ++k) {
            check_t c = {calloc(counts[k], sizeof(atomic_uint)), counts[k]};
            if (!c.visits) abort();
            for (size_t i = 0; i < c.count; ++i) atomic_init(&c.visits[i], 0);
            unsigned weights[4] = {3, 2, 1, 4};
            for (size_t mode = 0; mode < 10; ++mode) {
            const size_t policy = mode % 5;
            const size_t blocks[] = {0, 0, 1, 128, 512};
            bt44_pool_t* p = bt44_pool_create(c.count, w, cpus, visit, &c, policy == 1 ? weights : NULL, blocks[policy], true, mode >= 5);
            if (!p) abort();
            for (unsigned gen = 1; gen <= 512; ++gen) {
                if (bt44_pool_dispatch(p) != c.count) abort();
                for (size_t i = 0; i < c.count; ++i)
                    if (atomic_load_explicit(&c.visits[i], memory_order_relaxed) != gen) abort();
            }
            bt44_pool_destroy(p); ++cases;
            for (size_t i = 0; i < c.count; ++i) atomic_store(&c.visits[i], 0);
            }
            free(c.visits);
        }
    }
    if (bt44_pool_create(0, 1, cpus, visit, NULL, NULL, 0, false, false) || bt44_pool_create(1, 0, cpus, visit, NULL, NULL, 0, false, false)) abort();
    int invalid[] = {cpus[0], cpus[0]};
    if (bt44_pool_create(1, 2, invalid, visit, NULL, NULL, 0, false, false)) abort();
    /* Force a later pthread_create failure if a disallowed logical CPU exists. */
    for (int i = 0; i < CPU_SETSIZE; ++i) if (!CPU_ISSET((size_t)i, &allowed)) {
        /* Disallowed by the inherited mask does not necessarily mean disallowed
         * by cpuset; use the highest CPU ID, normally nonexistent. */
        int bad[] = {cpus[0], CPU_SETSIZE - 1};
        if (bad[0] == bad[1]) break;
        bt44_pool_t* p = bt44_pool_create(1, 2, bad, visit, NULL, NULL, 0, false, false);
        if (p) bt44_pool_destroy(p);
        else puts("partial-create failure cleanup: PASS");
        break;
    }
    printf("%zu partition cases, 512 synchronous generations each: PASS\n", cases);
}
