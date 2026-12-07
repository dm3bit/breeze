// SPDX-License-Identifier: MIT
/* Compile the fingerprinted compact executor exactly once in this TU.
 * Its tick path is shared by every benchmark layout. */
#include "bt11p3e2a_executor.c"
#include "bt11p3a_storage.h"

size_t bt11p3a_alignment(void)
{
    return _Alignof(bt11p2d_instance_t);
}

bt11p2d_instance_t* bt11p3a_init(const breeze_tree_t* tree, void* context,
    void* storage, size_t size)
{
    if (!tree || !context || !storage || size < sizeof(bt11p2d_instance_t) ||
        (uintptr_t)storage % bt11p3a_alignment()) return NULL;
    bt11p2d_instance_t* instance = storage;
    instance->header = (compact_header_t){.tree=tree, .context=context, .memory=&instance->state};
    instance->state = (compact_state_t){0};
    for (size_t i=0; i<CURSOR_COUNT; ++i) instance->state.cursors[i]=COMPACT_INVALID_CURSOR;
    return instance;
}

breeze_error_t bt11p3a_fini(bt11p2d_instance_t* instance)
{
    /* Reset/cancel while storage remains valid. The caller owns its lifetime. */
    return bt11p2d_abort(instance);
}
