// SPDX-License-Identifier: MIT
#ifndef BREEZE_INSPECT_H
#define BREEZE_INSPECT_H

#include "breeze.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Public inspection kinds, independent of private runtime enum values. */
typedef enum {
    BREEZE_INSPECT_ACTION,
    BREEZE_INSPECT_CONDITION,
    BREEZE_INSPECT_SEQUENCE,
    BREEZE_INSPECT_SELECTOR,
    BREEZE_INSPECT_PARALLEL,
    BREEZE_INSPECT_INVERTER,
    BREEZE_INSPECT_SUCCEEDER,
    BREEZE_INSPECT_FAILER,
    BREEZE_INSPECT_REPEAT,
    BREEZE_INSPECT_RETRY,
    BREEZE_INSPECT_TIMEOUT,
    BREEZE_INSPECT_TIMEOUT_TIME,
    BREEZE_INSPECT_COOLDOWN,
    BREEZE_INSPECT_COOLDOWN_TIME,
    BREEZE_INSPECT_REPEAT_FOREVER,
    BREEZE_INSPECT_REPEAT_UNTIL_FAILURE,
    BREEZE_INSPECT_RETRY_UNTIL_SUCCESS,
} breeze_inspect_kind_t;

typedef struct {
    breeze_inspect_kind_t kind;
    /* Exclusive subtree end in preorder; may equal the tree node count. */
    size_t subtree_end;
    bool has_state;
    union {
        struct {
            size_t state_size;
            size_t state_alignment;
        } action;
        breeze_composite_policy_t composite_policy;
        breeze_parallel_policy_t parallel_policy;
        size_t count; /* Repeat, Retry, Timeout, Cooldown. */
        double duration; /* TimeoutTime, CooldownTime, in seconds. */
    } config;
} breeze_node_info_t;

/* Root index is 0. A node has children iff subtree_end > index + 1.
 * Direct children start at index + 1; advance by each child's subtree_end
 * until reaching the parent's subtree_end. No allocations or callbacks.
 * On error, info is unchanged. Requires a live finalized definition. */
breeze_error_t breeze_tree_inspect_node(
    const breeze_tree_t* tree,
    size_t index,
    breeze_node_info_t* info
);

#ifdef __cplusplus
}
#endif

#endif /* BREEZE_INSPECT_H */
