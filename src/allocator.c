// SPDX-License-Identifier: MIT
#include "breeze_allocator.h"

#include <stdlib.h>

static void* default_allocate(void* context, size_t size)
{
    (void)context;
    return malloc(size);
}

static void* default_reallocate(
    void* context,
    void* pointer,
    size_t old_size,
    size_t new_size
)
{
    (void)context;
    (void)old_size;
    return realloc(pointer, new_size);
}

static void default_deallocate(void* context, void* pointer, size_t size)
{
    (void)context;
    (void)size;
    free(pointer);
}

breeze_allocator_t breeze_allocator_default(void)
{
    return (breeze_allocator_t){
        .context = NULL,
        .allocate = default_allocate,
        .reallocate = default_reallocate,
        .deallocate = default_deallocate,
    };
}

bool breeze_allocator_is_valid(const breeze_allocator_t* allocator)
{
    return allocator && allocator->allocate && allocator->reallocate && allocator->deallocate;
}
