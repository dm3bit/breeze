// SPDX-License-Identifier: MIT
#ifndef BREEZE_INSTANCE_H
#define BREEZE_INSTANCE_H

#include "state.h"
#ifdef BREEZE_ENABLE_TRACE
#include "breeze_trace.h"
#endif

struct breeze_instance {
    const breeze_tree_t* tree;
    void* context;
    unsigned char* memory;
    bool busy;
    unsigned char ownership;
#ifdef BREEZE_ENABLE_TRACE
    breeze_trace_fn trace_sink;
    void* trace_context;
#endif
};

/* Offsets originate from the validated, finalized definition. */
static inline void* breeze_instance_state(
    breeze_instance_t* instance,
    size_t offset
)
{
    if (offset == BREEZE_INVALID_STATE_OFFSET) {
        return NULL;
    }

    return instance->memory + offset;
}

#endif /* BREEZE_INSTANCE_H */
