// SPDX-License-Identifier: MIT
#include "runtime.h"
#include "action.h"

#include <math.h>

/*
 * Keeping complex execution paths out of the dispatcher improves GCC
 * leaf and composite execution (BT7.1b–BT7.1e). Clang retains default
 * inlining to avoid a measured regression in nested reactive traversal.
 */
#if defined(__GNUC__) && !defined(__clang__)
#define BREEZE_NOINLINE_COMPLEX __attribute__((noinline))
#else
#define BREEZE_NOINLINE_COMPLEX
#endif

static breeze_error_t tick_action(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    const breeze_action_definition_t* action = &node->data.action;
    const breeze_action_desc_t* desc = &action->desc;
    breeze_action_state_t* state =
        breeze_instance_state(instance, node->state_offset);
    void* user_state = breeze_instance_state(instance, action->user_state_offset);

    if (!state->active) {
        state->active = true;
        BREEZE_TRACE(instance, .kind = BREEZE_TRACE_ACTION_ENTER,
            .index = (size_t)(node - instance->tree->nodes));

        if (desc->enter) {
            desc->enter(instance->context, desc->parameters, user_state);
        }
    }

    const breeze_status_t result =
        desc->tick(instance->context, desc->parameters, user_state);

    switch (result) {
        case BREEZE_SUCCESS:
            finish_action_prepared(instance, node, state, user_state, BREEZE_EXIT_SUCCESS);
            break;

        case BREEZE_FAILURE:
            finish_action_prepared(instance, node, state, user_state, BREEZE_EXIT_FAILURE);
            break;

        case BREEZE_RUNNING:
            break;

        default:
            return BREEZE_ERROR_INVALID_STATUS;
    }

    *status = result;
    return BREEZE_ERROR_NONE;
}

/* Carry the resolved immutable descriptor through dispatch. Persistent state
 * and public trace/cancellation identities remain preorder indices. */
static breeze_error_t tick_node(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
);

/* Reject the incomplete upper interval before reducing a uniform draw.
 * A 64-bit limit represents 2^32 even when bound divides that range. */
static uint32_t random_candidate(breeze_instance_t* instance,
    const breeze_random_selector_desc_t* desc, uint32_t bound)
{
    if (bound == 1) {
        return 0;
    }
    const uint64_t range = UINT64_C(1) << 32;
    const uint64_t limit = range - range % bound;
    uint32_t draw;
    do {
        draw = desc->random(instance->context, desc->parameters);
    } while ((uint64_t)draw >= limit);
    return draw % bound;
}

/* Normalize against the remaining maximum on each draw, so neither the
 * sum nor intermediate products overflow. Even tiny positive weights remain
 * candidates after larger weights are exhausted. */
static uint32_t weighted_candidate(breeze_instance_t* instance,
    const breeze_random_selector_desc_t* desc, const breeze_selection_state_t* state)
{
    if (state->remaining == 1) {
        return 0;
    }
    const double* weights = instance->tree->weights;
    double maximum = 0.0;
    for (uint32_t i = 0; i < state->remaining; ++i) {
        const double weight = weights ? weights[state->candidates[i]] : 1.0;
        if (weight > maximum) {
            maximum = weight;
        }
    }
    double sum = 0.0;
    for (uint32_t i = 0; i < state->remaining; ++i) {
        sum += (weights ? weights[state->candidates[i]] : 1.0) / maximum;
    }
    const uint64_t high = desc->random(instance->context, desc->parameters) >> 5;
    const uint64_t low = desc->random(instance->context, desc->parameters) >> 6;
    const double fraction = (double)((high << 26) | low) / 9007199254740992.0;
    const double target = fraction * sum;
    double cumulative = 0.0;
    uint32_t last = 0;
    for (uint32_t i = 0; i < state->remaining; ++i) {
        const double weight = (weights ? weights[state->candidates[i]] : 1.0) / maximum;
        if (weight > 0.0) {
            last = i;
            cumulative += weight;
            if (target < cumulative) {
                return i;
            }
        }
    }
    /* Multiplication or accumulation may round to the upper endpoint. */
    return last;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_random_selector(
    breeze_instance_t* instance, const breeze_node_t* node, breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    breeze_selection_state_t* state = breeze_instance_state(instance, node->state_offset);
    const bool weighted = node->type == BREEZE_NODE_WEIGHTED_SELECTOR;
    const double* weights = instance->tree->weights;
    if (state->running_child == BREEZE_INVALID_NODE_INDEX) {
        uint32_t count = 0;
        for (breeze_node_index_t child = (breeze_node_index_t)(node - nodes) + 1;
             child < node->subtree_end; child = nodes[child].subtree_end) {
            if (!weighted || !weights || weights[child] > 0.0) {
                state->candidates[count++] = child;
            }
        }
        state->remaining = count;
    }
    for (;;) {
        if (state->running_child == BREEZE_INVALID_NODE_INDEX) {
            if (!state->remaining) {
                *status = BREEZE_FAILURE;
                return BREEZE_ERROR_NONE;
            }
            const uint32_t pick = weighted
                ? weighted_candidate(instance, &node->data.random_selector.desc, state)
                : random_candidate(instance, &node->data.random_selector.desc, state->remaining);
            state->running_child = state->candidates[pick];
            state->candidates[pick] = state->candidates[--state->remaining];
        }
        const breeze_error_t error = tick_node(instance, &nodes[state->running_child], status);
        if (error != BREEZE_ERROR_NONE || *status == BREEZE_RUNNING) {
            return error;
        }
        state->running_child = BREEZE_INVALID_NODE_INDEX;
        if (*status == BREEZE_SUCCESS) {
            breeze_selection_clear(state);
            return BREEZE_ERROR_NONE;
        }
    }
}

/* A max heap ranks higher scores first, with preorder index as the tie-break.
 * Pop on demand: O(k) preparation, O(log k) fallback, O(k log k) exhaustion.
 * Memory selectors retain the heap; reactive selectors rebuild it each visit. */
static bool utility_better(breeze_utility_candidate_t a, breeze_utility_candidate_t b)
{
    return a.score > b.score || (a.score == b.score && a.child < b.child);
}

static void utility_sift(breeze_utility_candidate_t* entries, size_t count, size_t root)
{
    const breeze_utility_candidate_t value = entries[root];
    while (root < count / 2) {
        size_t child = root * 2 + 1;
        if (child + 1 < count && utility_better(entries[child + 1], entries[child])) {
            ++child;
        }
        if (!utility_better(entries[child], value)) {
            break;
        }
        entries[root] = entries[child];
        root = child;
    }
    entries[root] = value;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_utility_selector(
    breeze_instance_t* instance, const breeze_node_t* node, breeze_status_t* status)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    breeze_utility_state_t* state = breeze_instance_state(instance, node->state_offset);
    const bool reactive = node->data.utility_selector.desc.policy == BREEZE_COMPOSITE_REACTIVE;
    if (reactive || state->running_child == BREEZE_INVALID_NODE_INDEX) {
        const breeze_node_index_t previous = state->running_child;
        uint32_t count = 0;
        double current_score = 0.0;
        double best_score = 0.0;
        const breeze_utility_entry_t* entries = instance->tree->utilities;
        if (!entries) {
            return BREEZE_ERROR_INVALID_STRUCTURE;
        }
        for (breeze_node_index_t child = (breeze_node_index_t)(node - nodes) + 1;
             child < node->subtree_end; child = nodes[child].subtree_end) {
            if (!entries[child].callback) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            const double score = entries[child].callback(instance->context, entries[child].parameters);
            if (!isfinite(score)) {
                return BREEZE_ERROR_INVALID_UTILITY;
            }
            if (reactive && child == previous) {
                current_score = score;
            } else if (score > 0.0) {
                state->candidates[count++] = (breeze_utility_candidate_t){score, child};
                if (score > best_score) {
                    best_score = score;
                }
            }
        }
        /* The previous child is excluded from the fallback heap whether it
         * is retained or preempted. Never restart it during this visit.
         * Validate all scores before making any lifecycle changes. */
        if (reactive && previous != BREEZE_INVALID_NODE_INDEX &&
            (current_score <= 0.0 ||
             best_score - current_score > node->data.utility_selector.desc.switch_threshold)) {
            breeze_runtime_abort_subtree(instance, previous);
            state->running_child = BREEZE_INVALID_NODE_INDEX;
        }
        state->remaining = count;
        for (size_t i = count / 2; i > 0; --i) {
            utility_sift(state->candidates, count, i - 1);
        }
    }
    for (;;) {
        if (state->running_child == BREEZE_INVALID_NODE_INDEX) {
            if (!state->remaining) {
                *status = BREEZE_FAILURE;
                return BREEZE_ERROR_NONE;
            }
            state->running_child = state->candidates[0].child;
            if (--state->remaining) {
                state->candidates[0] = state->candidates[state->remaining];
                utility_sift(state->candidates, state->remaining, 0);
            }
        }
        const breeze_error_t error = tick_node(instance, &nodes[state->running_child], status);
        if (error != BREEZE_ERROR_NONE || *status == BREEZE_RUNNING) {
            return error;
        }
        state->running_child = BREEZE_INVALID_NODE_INDEX;
        if (*status == BREEZE_SUCCESS) {
            breeze_utility_clear(state);
            return BREEZE_ERROR_NONE;
        }
    }
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_memory_composite(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t continue_status,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    breeze_composite_state_t* state =
        breeze_instance_state(instance, node->state_offset);

    const breeze_node_t* child = state->running_child == BREEZE_INVALID_NODE_INDEX
        ? node + 1 : &nodes[state->running_child];
    const breeze_node_t* end = &nodes[node->subtree_end];

    while (child < end) {
        breeze_status_t result;
        const breeze_error_t error = tick_node(instance, child, &result);

        if (error != BREEZE_ERROR_NONE) {
            return error;
        }

        if (result == BREEZE_RUNNING) {
            state->running_child = (breeze_node_index_t)(child - nodes);
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        if (result != continue_status) {
            state->running_child = BREEZE_INVALID_NODE_INDEX;
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        child = &nodes[child->subtree_end];
    }

    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = continue_status;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_reactive_composite(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t continue_status,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    breeze_composite_state_t* state =
        breeze_instance_state(instance, node->state_offset);
    const breeze_node_index_t previous = state->running_child;
    const breeze_node_t* child = node + 1;
    const breeze_node_t* end = &nodes[node->subtree_end];

    while (child < end) {
        breeze_status_t result;
        const breeze_error_t error = tick_node(instance, child, &result);

        if (error != BREEZE_ERROR_NONE) {
            return error;
        }

        if (result != continue_status) {
            /* An earlier child displaced the unvisited running subtree.
             * Evaluate the replacement before aborting the old branch. */
            if (previous != BREEZE_INVALID_NODE_INDEX && child < &nodes[previous]) {
                breeze_runtime_abort_subtree(instance, previous);
            }

            state->running_child = result == BREEZE_RUNNING
                ? (breeze_node_index_t)(child - nodes) : BREEZE_INVALID_NODE_INDEX;
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        child = &nodes[child->subtree_end];
    }

    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = continue_status;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_parallel(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    breeze_parallel_child_state_t* children =
        breeze_instance_state(instance, node->state_offset);
    const bool all = node->data.parallel.policy == BREEZE_PARALLEL_ALL;
    const breeze_status_t decisive = all ? BREEZE_FAILURE : BREEZE_SUCCESS;
    bool running = false;
    const breeze_node_t* child = node + 1;

    for (size_t i = 0; i < node->data.parallel.child_count; ++i) {
        if (children[i] == BREEZE_PARALLEL_CHILD_PENDING ||
            children[i] == BREEZE_PARALLEL_CHILD_RUNNING) {
            breeze_status_t result;
            const breeze_error_t error = tick_node(instance, child, &result);

            if (error != BREEZE_ERROR_NONE) {
                return error;
            }

            if (result == decisive) {
                /* Reset cached results and abort all remaining active descendants
                 * in declaration order, including unvisited running siblings. */
                breeze_runtime_abort_subtree(instance, (breeze_node_index_t)(node - nodes));
                *status = result;
                return BREEZE_ERROR_NONE;
            }

            children[i] = result == BREEZE_RUNNING ? BREEZE_PARALLEL_CHILD_RUNNING :
                result == BREEZE_SUCCESS ? BREEZE_PARALLEL_CHILD_SUCCESS :
                BREEZE_PARALLEL_CHILD_FAILURE;
        }

        if (children[i] == BREEZE_PARALLEL_CHILD_RUNNING) {
            running = true;
        }
        child = &nodes[child->subtree_end];
    }

    if (running) {
        *status = BREEZE_RUNNING;
    } else {
        /* Every child has completed with the non-decisive terminal status. */
        for (size_t i = 0; i < node->data.parallel.child_count; ++i) {
            children[i] = BREEZE_PARALLEL_CHILD_PENDING;
        }
        *status = all ? BREEZE_SUCCESS : BREEZE_FAILURE;
    }
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_repetition(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    breeze_repetition_state_t* state = breeze_instance_state(instance, node->state_offset);
    const breeze_status_t counted = node->type == BREEZE_NODE_REPEAT
        ? BREEZE_SUCCESS : BREEZE_FAILURE;
    breeze_status_t result;
    const breeze_error_t error = tick_node(instance, node + 1, &result);

    if (error != BREEZE_ERROR_NONE) {
        return error;
    }
    if (result == BREEZE_RUNNING) {
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    if (result != counted || ++state->completed == node->data.repetition_limit) {
        state->completed = 0;
        *status = result;
    } else {
        *status = BREEZE_RUNNING;
    }
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_timeout(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    breeze_timeout_state_t* state = breeze_instance_state(instance, node->state_offset);
    breeze_status_t result;
    const breeze_error_t error = tick_node(instance, node + 1, &result);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }

    if (result != BREEZE_RUNNING) {
        state->evaluated = 0;
    } else if (++state->evaluated == node->data.timeout_ticks) {
        state->evaluated = 0;
        breeze_runtime_abort_subtree(instance, (breeze_node_index_t)(node - instance->tree->nodes) + 1u);
        result = BREEZE_FAILURE;
    }
    *status = result;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_timeout_time(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.timeout_time.clock(
        instance->context, node->data.timeout_time.parameters
    );
    if (!isfinite(now) || now < 0.0 || (state->active && now < state->previous)) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, (breeze_node_index_t)(node - instance->tree->nodes) + 1u);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (!state->active) {
        state->started = now;
        state->previous = now;
    }
    if (now - state->started >= node->data.timeout_time.duration) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, (breeze_node_index_t)(node - instance->tree->nodes) + 1u);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    state->active = true;
    state->previous = now;
    const breeze_error_t error = tick_node(instance, node + 1, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_cooldown(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    breeze_cooldown_state_t* state = breeze_instance_state(instance, node->state_offset);
    if (state->remaining != 0) {
        --state->remaining;
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    const breeze_error_t error = tick_node(instance, node + 1, status);
    if (error == BREEZE_ERROR_NONE && *status == BREEZE_SUCCESS) {
        state->remaining = node->data.cooldown_ticks;
    }
    return error;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_cooldown_time(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.cooldown_time.clock(
        instance->context, node->data.cooldown_time.parameters
    );
    if (!isfinite(now) || now < 0.0 ||
        ((state->running || state->cooling) && now < state->previous)) {
        /* Fail closed: a broken clock cannot bypass a completed cooldown. */
        if (state->running) {
            *state = (breeze_cooldown_time_state_t) {0};
            breeze_runtime_abort_subtree(instance, (breeze_node_index_t)(node - instance->tree->nodes) + 1u);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (state->cooling) {
        state->previous = now;
        if (now - state->started < node->data.cooldown_time.duration) {
            *status = BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;
        }
        *state = (breeze_cooldown_time_state_t) {0};
    }
    const breeze_error_t error = tick_node(instance, node + 1, status);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }
    state->previous = now;
    state->running = *status == BREEZE_RUNNING;
    if (*status == BREEZE_SUCCESS && node->data.cooldown_time.duration > 0.0) {
        state->started = now;
        state->cooling = true;
    } else if (!state->running) {
        *state = (breeze_cooldown_time_state_t) {0};
    }
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_extended_decorator(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    switch (node->type) {
        case BREEZE_NODE_REPEAT_FOREVER:
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS: {
            breeze_status_t result;
            const breeze_error_t error = tick_node(instance, node + 1, &result);
            if (error != BREEZE_ERROR_NONE) {
                return error;
            }

            if (node->type == BREEZE_NODE_RETRY_UNTIL_SUCCESS) {
                *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
            } else if (result == BREEZE_FAILURE) {
                *status = node->type == BREEZE_NODE_REPEAT_UNTIL_FAILURE
                    ? BREEZE_SUCCESS : BREEZE_FAILURE;
            } else {
                *status = BREEZE_RUNNING;
            }
            return BREEZE_ERROR_NONE;
        }

        case BREEZE_NODE_TIMEOUT:
            return tick_timeout(instance, node, status);

        case BREEZE_NODE_TIMEOUT_TIME:
            return tick_timeout_time(instance, node, status);

        case BREEZE_NODE_COOLDOWN:
            return tick_cooldown(instance, node, status);

        case BREEZE_NODE_COOLDOWN_TIME:
            return tick_cooldown_time(instance, node, status);

        default:
            return BREEZE_ERROR_UNSUPPORTED_NODE;
    }
}

#ifdef BREEZE_ENABLE_TRACE
static breeze_error_t tick_node_impl(
#else
static breeze_error_t tick_node(
#endif
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    switch (node->type) {
        case BREEZE_NODE_ACTION:
            return tick_action(instance, node, status);

        case BREEZE_NODE_CONDITION:
            *status = node->data.condition.callback(
                instance->context, node->data.condition.parameters
            ) ? BREEZE_SUCCESS : BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_INVERTER: {
            breeze_status_t child_status;
            const breeze_error_t error = tick_node(instance, node + 1, &child_status);

            if (error != BREEZE_ERROR_NONE) {
                return error;
            }

            switch (child_status) {
                case BREEZE_SUCCESS:
                    *status = BREEZE_FAILURE;
                    break;
                case BREEZE_FAILURE:
                    *status = BREEZE_SUCCESS;
                    break;
                case BREEZE_RUNNING:
                    *status = BREEZE_RUNNING;
                    break;
                default:
                    return BREEZE_ERROR_INVALID_STATUS;
            }
            return BREEZE_ERROR_NONE;
        }

        case BREEZE_NODE_SUCCEEDER:
        case BREEZE_NODE_FAILER: {
            breeze_status_t result;
            const breeze_error_t error = tick_node(instance, node + 1, &result);
            if (error != BREEZE_ERROR_NONE) {
                return error;
            }
            *status = result == BREEZE_RUNNING ? BREEZE_RUNNING :
                node->type == BREEZE_NODE_SUCCEEDER ? BREEZE_SUCCESS : BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;
        }

        case BREEZE_NODE_REPEAT:
        case BREEZE_NODE_RETRY:
            return tick_repetition(instance, node, status);

        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR:
            if (node->data.composite.policy == BREEZE_COMPOSITE_REACTIVE) {
                return tick_reactive_composite(
                    instance,
                    node,
                    node->data.composite.continue_status,
                    status
                );
            }
            return tick_memory_composite(
                instance,
                node,
                node->data.composite.continue_status,
                status
            );

        case BREEZE_NODE_UTILITY_SELECTOR:
            return tick_utility_selector(instance, node, status);

        case BREEZE_NODE_WEIGHTED_SELECTOR:
        case BREEZE_NODE_RANDOM_SELECTOR:
            return tick_random_selector(instance, node, status);

        case BREEZE_NODE_PARALLEL:
            return tick_parallel(instance, node, status);

        default:
            return tick_extended_decorator(instance, node, status);
    }
}

#ifdef BREEZE_ENABLE_TRACE
static breeze_error_t tick_node(
    breeze_instance_t* instance,
    const breeze_node_t* node,
    breeze_status_t* status
)
{
    const size_t index = (size_t)(node - instance->tree->nodes);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = index);
    const breeze_error_t error = tick_node_impl(instance, node, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = index,
        .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}
#endif

breeze_error_t breeze_tick(breeze_instance_t* instance, breeze_status_t* status)
{
    if (!instance || !status) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }

    instance->busy = true;
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_TICK_BEGIN, .index = BREEZE_TRACE_NO_NODE);
    breeze_status_t result;
    const breeze_error_t error = tick_node(instance, instance->tree->nodes, &result);

    if (error == BREEZE_ERROR_NONE) {
        *status = result;
    } else {
        breeze_runtime_reset(instance);
    }

    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_TICK_END, .index = BREEZE_TRACE_NO_NODE,
        .error = error, .status = error == BREEZE_ERROR_NONE ? result : BREEZE_FAILURE);
    instance->busy = false;
    return error;
}
