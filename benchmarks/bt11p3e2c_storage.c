// SPDX-License-Identifier: MIT
/* Compile the fingerprinted compact executor exactly once in this TU.
 * Its tick path is shared by every benchmark layout. */
#include "bt11p3e2c_executor.c"
#include "bt11p3e2b_storage.h"

size_t bt11p3a_alignment(void)
{
    return _Alignof(bt11p2d_instance_t);
}

bt11p2d_instance_t* bt11p3e2b_init(const breeze_tree_t* tree, void* context,
    void* storage, size_t size, void* cold, size_t cold_size)
{
    if (!tree || !context || !storage || size < sizeof(bt11p2d_instance_t) ||
        (uintptr_t)storage % bt11p3a_alignment()) return NULL;
    if (!cold || cold_size < sizeof(cold_state_t) ||
        (uintptr_t)cold % _Alignof(cold_state_t)) return NULL;
    const uintptr_t a=(uintptr_t)storage, b=(uintptr_t)cold;
    if (a<=b ? b-a<sizeof(bt11p2d_instance_t) : a-b<sizeof(cold_state_t)) return NULL;
    bt11p2d_instance_t* instance = storage;
    instance->header = (compact_header_t){.tree=tree, .context=context, .memory=&instance->state, .cold=cold};
    instance->state = (compact_state_t){0};
    *instance->header.cold = (cold_state_t){0};
    for (size_t i=0; i<CURSOR_COUNT; ++i) instance->state.cursors[i]=COMPACT_INVALID_CURSOR;
    return instance;
}

breeze_error_t bt11p3a_fini(bt11p2d_instance_t* instance)
{
    /* Reset/cancel while storage remains valid. The caller owns its lifetime. */
    return bt11p2d_abort(instance);
}

size_t bt11p3e2b_cold_size(void) { return sizeof(cold_state_t); }
size_t bt11p3e2b_cold_alignment(void) { return _Alignof(cold_state_t); }
