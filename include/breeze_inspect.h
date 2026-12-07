// SPDX-License-Identifier: MIT
#ifndef BREEZE_INSPECT_H
#define BREEZE_INSPECT_H

#include "breeze.h"
#include <stdint.h>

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
    BREEZE_INSPECT_RANDOM_SELECTOR,
    BREEZE_INSPECT_WEIGHTED_SELECTOR,
    BREEZE_INSPECT_UTILITY_SELECTOR,
} breeze_inspect_kind_t;

typedef struct {
    breeze_inspect_kind_t kind;
    /* Exclusive subtree end in preorder; may equal the tree node count. */
    size_t subtree_end;
    bool has_state;
    /* Optional immutable metadata. Name is borrowed from the tree. */
    const char* name;
    uint64_t id; /* Zero means no identifier. */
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

/* Annotate the most recently appended node (end() does not change it).
 * Names are copied immediately; NULL clears the name. Zero clears the ID.
 * IDs are application-defined labels; uniqueness is not enforced.
 * Failure is sticky, as with other builder operations. */
bool breeze_builder_set_node_name(breeze_builder_t* builder, const char* name);
bool breeze_builder_set_node_id(breeze_builder_t* builder, uint64_t id);

/* Root index is 0. A node has children iff subtree_end > index + 1.
 * Direct children start at index + 1; advance by each child's subtree_end
 * until reaching the parent's subtree_end. No allocations or callbacks.
 * On error, info is unchanged. Requires a live finalized definition. */
breeze_error_t breeze_tree_inspect_node(
    const breeze_tree_t* tree,
    size_t index,
    breeze_node_info_t* info
);

/* Local interpreter state, not a historical evaluation result. */
/* Inspect a weighted selector's direct child by ordinal. O(ordinal + 1).
 * Output is unchanged on error. */
breeze_error_t breeze_tree_inspect_child_weight(
    const breeze_tree_t* tree, size_t index, size_t ordinal, double* weight
);

typedef enum {
    BREEZE_INSPECT_STATE_NONE,
    BREEZE_INSPECT_STATE_ACTION,
    BREEZE_INSPECT_STATE_COMPOSITE,
    BREEZE_INSPECT_STATE_PARALLEL,
    BREEZE_INSPECT_STATE_REPETITION,
    BREEZE_INSPECT_STATE_TIMEOUT,
    BREEZE_INSPECT_STATE_TIMEOUT_TIME,
    BREEZE_INSPECT_STATE_COOLDOWN,
    BREEZE_INSPECT_STATE_COOLDOWN_TIME,
} breeze_inspect_state_kind_t;

typedef enum {
    BREEZE_INSPECT_CHILD_PENDING,
    BREEZE_INSPECT_CHILD_RUNNING,
    BREEZE_INSPECT_CHILD_SUCCESS,
    BREEZE_INSPECT_CHILD_FAILURE,
} breeze_inspect_child_state_t;

typedef struct {
    breeze_inspect_state_kind_t kind;
    union {
        bool action_active;
        size_t running_child; /* Preorder index; SIZE_MAX means no cursor. */
        size_t parallel_child_count;
        size_t completed; /* Finite Repeat/Retry progress. */
        size_t evaluated; /* Timeout progress. */
        struct {
            bool active;
            double started;
            double previous;
        } timeout_time;
        size_t remaining; /* Cooldown: future blocked visits. */
        struct {
            bool running;
            bool cooling;
            double started; /* Meaningful only when cooling. */
            double previous; /* Meaningful when running or cooling. */
        } cooldown_time;
    } state;
} breeze_node_state_info_t;

/* Inspect a quiescent instance. No callbacks, allocation or mutation.
 * Timed state reflects the last observed sample, not the current clock.
 * Returns BUSY during tick/abort callbacks. Caller synchronizes concurrent
 * access and lifetime. Output is unchanged on error. O(1). */
breeze_error_t breeze_instance_inspect_node(
    const breeze_instance_t* instance,
    size_t index,
    breeze_node_state_info_t* info
);

/* Cached Parallel state, by zero-based direct-child ordinal (not preorder
 * index). PENDING means no cached result in the current activation.
 * Terminal Parallel completion resets the cache. Same rules as above. */
breeze_error_t breeze_instance_inspect_parallel_child(
    const breeze_instance_t* instance,
    size_t index,
    size_t ordinal,
    breeze_inspect_child_state_t* state
);

#ifdef __cplusplus
}
#endif

#endif /* BREEZE_INSPECT_H */
