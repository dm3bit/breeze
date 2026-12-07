// SPDX-License-Identifier: MIT
#ifndef BT11P4_3_POOL_H
#define BT11P4_3_POOL_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
typedef struct bt43_pool bt43_pool_t;
typedef uint64_t (*bt43_range_fn)(void*, size_t, size_t);
/* Single coordinator; synchronous dispatch, no recursive dispatch.
 * CPUs are Linux logical CPU IDs. Callback data remains valid until return. */
bt43_pool_t* bt43_pool_create(size_t count, size_t workers, const int* cpus,
    bt43_range_fn fn, void* context, const unsigned* weights, size_t block, bool profile);
void bt43_pool_report(bt43_pool_t* pool, FILE* output);
void bt43_pool_clear_stats(bt43_pool_t* pool);
uint64_t bt43_pool_dispatch(bt43_pool_t* pool);
void bt43_pool_destroy(bt43_pool_t* pool);
#endif
