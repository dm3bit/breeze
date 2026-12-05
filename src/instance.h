// SPDX-License-Identifier: MIT
#ifndef BREEZE_INSTANCE_H
#define BREEZE_INSTANCE_H

#include "state.h"

struct breeze_instance {
    const breeze_tree_t* tree;
    void* context;
    unsigned char* memory;
    bool busy;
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
