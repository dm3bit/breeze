// SPDX-License-Identifier: MIT
#ifndef BREEZE_STATE_H
#define BREEZE_STATE_H

#include "tree.h"

typedef struct {
    bool active;
} breeze_action_state_t;

typedef struct {
    breeze_node_index_t running_child;
} breeze_composite_state_t;

/* Candidate roots occupy the flexible array, in mutable draw order. */
typedef struct {
    breeze_node_index_t running_child;
    uint32_t remaining;
    breeze_node_index_t candidates[];
} breeze_selection_state_t;

static inline void breeze_selection_clear(breeze_selection_state_t* state)
{
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    state->remaining = 0;
}

typedef struct {
    double score;
    breeze_node_index_t child;
} breeze_utility_candidate_t;

typedef struct {
    breeze_node_index_t running_child;
    uint32_t remaining;
    breeze_utility_candidate_t candidates[];
} breeze_utility_state_t;

static inline void breeze_utility_clear(breeze_utility_state_t* state)
{
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    state->remaining = 0;
}

typedef struct {
    size_t completed;
} breeze_repetition_state_t;

typedef struct {
    size_t evaluated;
} breeze_timeout_state_t;

typedef struct {
    double started;
    double previous;
    bool active;
} breeze_timeout_time_state_t;

typedef struct {
    size_t remaining;
} breeze_cooldown_state_t;

typedef struct {
    double started;
    double previous;
    bool running;
    bool cooling;
} breeze_cooldown_time_state_t;

/* One entry per direct child, in declaration order. */
enum {
    BREEZE_PARALLEL_CHILD_PENDING = 0,
    BREEZE_PARALLEL_CHILD_RUNNING,
    BREEZE_PARALLEL_CHILD_SUCCESS,
    BREEZE_PARALLEL_CHILD_FAILURE,
};
typedef uint8_t breeze_parallel_child_state_t;

#endif /* BREEZE_STATE_H */
