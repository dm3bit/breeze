// SPDX-License-Identifier: MIT
#ifndef BREEZE_RUNTIME_H
#define BREEZE_RUNTIME_H

#include "instance.h"

/* Internal cancellation primitive. Caller holds the instance busy guard. */
void breeze_runtime_abort_subtree(
    breeze_instance_t* instance,
    breeze_node_index_t root
);

#endif /* BREEZE_RUNTIME_H */
