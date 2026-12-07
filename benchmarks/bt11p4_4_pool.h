// SPDX-License-Identifier: MIT
#ifndef BT11P4_4_POOL_H
#define BT11P4_4_POOL_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
typedef struct bt44_pool bt44_pool_t;
typedef uint64_t (*bt44_range_fn)(void*, size_t, size_t);
/* Single coordinator; synchronous dispatch, no recursive dispatch.
 * CPUs are Linux logical CPU IDs. Callback data remains valid until return.
 * If participate is true, the caller executes slot 0 and must set its own
 * CPU affinity if desired; only slots 1..workers-1 are spawned. */
bt44_pool_t* bt44_pool_create(size_t count, size_t workers, const int* cpus,
    bt44_range_fn fn, void* context, const unsigned* weights, size_t block, bool profile, bool participate);
void bt44_pool_report(bt44_pool_t* pool, FILE* output);
void bt44_pool_clear_stats(bt44_pool_t* pool);
uint64_t bt44_pool_dispatch(bt44_pool_t* pool);
void bt44_pool_destroy(bt44_pool_t* pool);
#endif
