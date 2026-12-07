// SPDX-License-Identifier: MIT
#ifndef BT11P4_1_POOL_H
#define BT11P4_1_POOL_H
#include <stddef.h>
#include <stdint.h>
typedef struct bt41_pool bt41_pool_t;
typedef uint64_t (*bt41_range_fn)(void*, size_t, size_t);
/* Single coordinator; synchronous dispatch, no recursive dispatch.
 * CPUs are Linux logical CPU IDs. Callback data remains valid until return. */
bt41_pool_t* bt41_pool_create(size_t count, size_t workers, const int* cpus,
    bt41_range_fn fn, void* context);
uint64_t bt41_pool_dispatch(bt41_pool_t* pool);
void bt41_pool_destroy(bt41_pool_t* pool);
#endif
