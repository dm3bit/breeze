// SPDX-License-Identifier: MIT
#ifndef BREEZE_ALLOCATOR_H
#define BREEZE_ALLOCATOR_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* All sizes are nonzero. Successful allocations must be suitably aligned
 * for any fundamental-aligned object that fits the requested size
 * (the C malloc alignment contract).
 * Reallocation preserves min(old_size, new_size) bytes; on failure the
 * original allocation remains valid. The pointer must be non-NULL and
 * old_size must equal the current requested size (not usable size).
 * Deallocation receives the exact requested size and a non-NULL pointer.
 * Callbacks must return normally. Context is borrowed, and synchronization
 * of shared allocator state is the application's responsibility. */
typedef void* (*breeze_allocate_fn)(void* context, size_t size);
typedef void* (*breeze_reallocate_fn)(
    void* context,
    void* pointer,
    size_t old_size,
    size_t new_size
);
typedef void (*breeze_deallocate_fn)(void* context, void* pointer, size_t size);

typedef struct {
    void* context;
    breeze_allocate_fn allocate;
    breeze_reallocate_fn reallocate;
    breeze_deallocate_fn deallocate;
} breeze_allocator_t;

/* Returns an independent descriptor backed by malloc/realloc/free. */
breeze_allocator_t breeze_allocator_default(void);

/* Checks descriptor completeness only, not callback behavior. NULL is
 * invalid; a NULL context is permitted. All three callbacks are required. */
bool breeze_allocator_is_valid(const breeze_allocator_t* allocator);

#ifdef __cplusplus
}
#endif

#endif /* BREEZE_ALLOCATOR_H */
