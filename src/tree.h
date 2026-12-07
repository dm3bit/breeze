// SPDX-License-Identifier: MIT
#ifndef BREEZE_TREE_H
#define BREEZE_TREE_H

#include <stdint.h>
#include "breeze.h"

#define BREEZE_INVALID_NODE_INDEX UINT32_MAX
#define BREEZE_INVALID_STATE_OFFSET SIZE_MAX
#define BREEZE_MAX_TREE_DEPTH 128u

typedef uint32_t breeze_node_index_t;

typedef enum {
    BREEZE_NODE_ACTION = 0,
    BREEZE_NODE_CONDITION,
    BREEZE_NODE_SEQUENCE,
    BREEZE_NODE_SELECTOR,
    BREEZE_NODE_PARALLEL,
    BREEZE_NODE_INVERTER,
    BREEZE_NODE_SUCCEEDER,
    BREEZE_NODE_FAILER,
    BREEZE_NODE_REPEAT,
    BREEZE_NODE_RETRY,
    BREEZE_NODE_TIMEOUT,
    BREEZE_NODE_TIMEOUT_TIME,
    BREEZE_NODE_COOLDOWN,
    BREEZE_NODE_COOLDOWN_TIME,
    BREEZE_NODE_REPEAT_FOREVER,
    BREEZE_NODE_REPEAT_UNTIL_FAILURE,
    BREEZE_NODE_RETRY_UNTIL_SUCCESS,
    BREEZE_NODE_RANDOM_SELECTOR,
    BREEZE_NODE_WEIGHTED_SELECTOR,
    BREEZE_NODE_UTILITY_SELECTOR,
} breeze_node_type_t;

static inline bool breeze_node_is_decorator(breeze_node_type_t type)
{
    return type == BREEZE_NODE_INVERTER || type == BREEZE_NODE_SUCCEEDER ||
           type == BREEZE_NODE_FAILER || type == BREEZE_NODE_REPEAT ||
           type == BREEZE_NODE_RETRY || type == BREEZE_NODE_TIMEOUT ||
           type == BREEZE_NODE_TIMEOUT_TIME || type == BREEZE_NODE_COOLDOWN ||
           type == BREEZE_NODE_COOLDOWN_TIME || type == BREEZE_NODE_REPEAT_FOREVER ||
           type == BREEZE_NODE_REPEAT_UNTIL_FAILURE || type == BREEZE_NODE_RETRY_UNTIL_SUCCESS;
}

typedef struct {
    breeze_action_desc_t desc;
    size_t user_state_offset;
} breeze_action_definition_t;

typedef struct {
    breeze_condition_fn callback;
    const void* parameters;
} breeze_condition_definition_t;

typedef struct {
    breeze_composite_policy_t policy;
    breeze_status_t continue_status; /* Prepared at finalization. */
} breeze_composite_definition_t;

typedef struct {
    breeze_parallel_policy_t policy;
    uint32_t child_count;
} breeze_parallel_definition_t;

typedef struct {
    breeze_node_type_t type;
    breeze_node_index_t subtree_end;
    size_t state_offset;
    union {
        breeze_action_definition_t action;
        breeze_condition_definition_t condition;
        breeze_composite_definition_t composite;
        breeze_parallel_definition_t parallel;
        struct {
            breeze_random_selector_desc_t desc;
            uint32_t child_count;
        } random_selector;
        struct {
            breeze_utility_selector_desc_t desc;
            uint32_t child_count;
        } utility_selector;
        size_t repetition_limit;
        size_t timeout_ticks;
        struct {
            double duration;
            breeze_clock_fn clock;
            const void* parameters;
        } timeout_time;
        size_t cooldown_ticks;
        struct {
            double duration;
            breeze_clock_fn clock;
            const void* parameters;
        } cooldown_time;
    } data;
} breeze_node_t;

typedef struct {
    size_t index;
    uint64_t id;
    const char* name;
} breeze_node_metadata_t;

typedef struct {
    size_t count;
    size_t size;
    breeze_node_metadata_t entries[];
} breeze_tree_metadata_t;

/* Sparse ownership records sorted by preorder index. Payload follows the
 * records at a max_align_t-aligned offset in the same allocation. */
typedef struct {
    size_t index;
    size_t size;
} breeze_owned_parameter_info_t;

typedef struct {
    size_t count;
    breeze_owned_parameter_info_t entries[];
} breeze_owned_parameters_t;

typedef struct {
    breeze_utility_fn callback;
    const void* parameters;
    size_t owned_size;
} breeze_utility_entry_t;

struct breeze_tree {
    breeze_node_t* nodes;
    size_t node_count;
    size_t instance_memory_size;
    size_t instance_memory_alignment;

    /* NULL for wholly stateless or wholly stateful trees. In the latter
     * case the index is implicit: 0, 1, ..., node_count - 1. */
    breeze_node_index_t* stateful_nodes;
    size_t stateful_node_count;
    breeze_owned_parameters_t* owned_parameters;
    /* Total allocation, including ownership records and alignment padding. */
    size_t owned_parameters_size;
    breeze_tree_metadata_t* metadata;
    /* Optional preorder-indexed incoming weights. NULL means all 1.0. */
    double* weights;
    breeze_utility_entry_t* utilities;
    breeze_allocator_t allocator;
};

breeze_error_t breeze_tree_validate(const breeze_node_t* nodes, size_t node_count);
breeze_error_t breeze_tree_create(
    const breeze_node_t* nodes,
    size_t node_count,
    breeze_tree_t** result
);

breeze_error_t breeze_tree_create_with_allocator(
    const breeze_node_t* nodes,
    size_t node_count,
    const breeze_allocator_t* allocator,
    breeze_tree_t** result
);

#endif /* BREEZE_TREE_H */
