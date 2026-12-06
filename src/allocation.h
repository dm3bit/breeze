// SPDX-License-Identifier: MIT
#ifndef BREEZE_ALLOCATION_H
#define BREEZE_ALLOCATION_H

#include "breeze_allocator.h"

static inline void* breeze_allocate(const breeze_allocator_t* allocator, size_t size)
{
    return allocator->allocate(allocator->context, size);
}

static inline void* breeze_resize(
    const breeze_allocator_t* allocator,
    void* pointer,
    size_t old_size,
    size_t new_size
)
{
    if (!pointer) {
        return breeze_allocate(allocator, new_size);
    }
    return allocator->reallocate(allocator->context, pointer, old_size, new_size);
}

static inline void breeze_deallocate(
    const breeze_allocator_t* allocator,
    void* pointer,
    size_t size
)
{
    if (pointer) {
        allocator->deallocate(allocator->context, pointer, size);
    }
}

#endif /* BREEZE_ALLOCATION_H */
