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
            finish_action(instance, node, BREEZE_EXIT_SUCCESS);
            break;

        case BREEZE_FAILURE:
            finish_action(instance, node, BREEZE_EXIT_FAILURE);
            break;

        case BREEZE_RUNNING:
            break;

        default:
            return BREEZE_ERROR_INVALID_STATUS;
    }

    *status = result;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t tick_node(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
);

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_memory_composite(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t continue_status,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    const breeze_node_t* node = &nodes[index];
    breeze_composite_state_t* state =
        breeze_instance_state(instance, node->state_offset);

    breeze_node_index_t child = state->running_child;
    if (child == BREEZE_INVALID_NODE_INDEX) {
        child = index + 1u;
    }

    while (child < node->subtree_end) {
        breeze_status_t result;
        const breeze_error_t error = tick_node(instance, child, &result);

        if (error != BREEZE_ERROR_NONE) {
            return error;
        }

        if (result == BREEZE_RUNNING) {
            state->running_child = child;
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        if (result != continue_status) {
            state->running_child = BREEZE_INVALID_NODE_INDEX;
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        child = nodes[child].subtree_end;
    }

    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = continue_status;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_reactive_composite(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t continue_status,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    const breeze_node_t* node = &nodes[index];
    breeze_composite_state_t* state =
        breeze_instance_state(instance, node->state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_node_index_t child = index + 1u;

    while (child < node->subtree_end) {
        breeze_status_t result;
        const breeze_error_t error = tick_node(instance, child, &result);

        if (error != BREEZE_ERROR_NONE) {
            return error;
        }

        if (result != continue_status) {
            /* An earlier child displaced the unvisited running subtree.
             * Evaluate the replacement before aborting the old branch. */
            if (previous != BREEZE_INVALID_NODE_INDEX && child < previous) {
                breeze_runtime_abort_subtree(instance, previous);
            }

            state->running_child = result == BREEZE_RUNNING
                ? child : BREEZE_INVALID_NODE_INDEX;
            *status = result;
            return BREEZE_ERROR_NONE;
        }

        child = nodes[child].subtree_end;
    }

    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = continue_status;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_parallel(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* nodes = instance->tree->nodes;
    const breeze_node_t* node = &nodes[index];
    breeze_parallel_child_state_t* children =
        breeze_instance_state(instance, node->state_offset);
    const bool all = node->data.parallel.policy == BREEZE_PARALLEL_ALL;
    const breeze_status_t decisive = all ? BREEZE_FAILURE : BREEZE_SUCCESS;
    bool running = false;
    breeze_node_index_t child = index + 1u;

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
                breeze_runtime_abort_subtree(instance, index);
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
        child = nodes[child].subtree_end;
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
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    breeze_repetition_state_t* state = breeze_instance_state(instance, node->state_offset);
    const breeze_status_t counted = node->type == BREEZE_NODE_REPEAT
        ? BREEZE_SUCCESS : BREEZE_FAILURE;
    breeze_status_t result;
    const breeze_error_t error = tick_node(instance, index + 1u, &result);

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
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    breeze_timeout_state_t* state = breeze_instance_state(instance, node->state_offset);
    breeze_status_t result;
    const breeze_error_t error = tick_node(instance, index + 1u, &result);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }

    if (result != BREEZE_RUNNING) {
        state->evaluated = 0;
    } else if (++state->evaluated == node->data.timeout_ticks) {
        state->evaluated = 0;
        breeze_runtime_abort_subtree(instance, index + 1u);
        result = BREEZE_FAILURE;
    }
    *status = result;
    return BREEZE_ERROR_NONE;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_timeout_time(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.timeout_time.clock(
        instance->context, node->data.timeout_time.parameters
    );
    if (!isfinite(now) || now < 0.0 || (state->active && now < state->previous)) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, index + 1u);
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
            breeze_runtime_abort_subtree(instance, index + 1u);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    state->active = true;
    state->previous = now;
    const breeze_error_t error = tick_node(instance, index + 1u, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_cooldown(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    breeze_cooldown_state_t* state = breeze_instance_state(instance, node->state_offset);
    if (state->remaining != 0) {
        --state->remaining;
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    const breeze_error_t error = tick_node(instance, index + 1u, status);
    if (error == BREEZE_ERROR_NONE && *status == BREEZE_SUCCESS) {
        state->remaining = node->data.cooldown_ticks;
    }
    return error;
}

static BREEZE_NOINLINE_COMPLEX breeze_error_t tick_cooldown_time(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.cooldown_time.clock(
        instance->context, node->data.cooldown_time.parameters
    );
    if (!isfinite(now) || now < 0.0 ||
        ((state->running || state->cooling) && now < state->previous)) {
        /* Fail closed: a broken clock cannot bypass a completed cooldown. */
        if (state->running) {
            *state = (breeze_cooldown_time_state_t) {0};
            breeze_runtime_abort_subtree(instance, index + 1u);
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
    const breeze_error_t error = tick_node(instance, index + 1u, status);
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
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];
    switch (node->type) {
        case BREEZE_NODE_REPEAT_FOREVER:
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS: {
            breeze_status_t result;
            const breeze_error_t error = tick_node(instance, index + 1u, &result);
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
            return tick_timeout(instance, index, status);

        case BREEZE_NODE_TIMEOUT_TIME:
            return tick_timeout_time(instance, index, status);

        case BREEZE_NODE_COOLDOWN:
            return tick_cooldown(instance, index, status);

        case BREEZE_NODE_COOLDOWN_TIME:
            return tick_cooldown_time(instance, index, status);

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
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    const breeze_node_t* node = &instance->tree->nodes[index];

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
            const breeze_error_t error = tick_node(instance, index + 1u, &child_status);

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
            const breeze_error_t error = tick_node(instance, index + 1u, &result);
            if (error != BREEZE_ERROR_NONE) {
                return error;
            }
            *status = result == BREEZE_RUNNING ? BREEZE_RUNNING :
                node->type == BREEZE_NODE_SUCCEEDER ? BREEZE_SUCCESS : BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;
        }

        case BREEZE_NODE_REPEAT:
        case BREEZE_NODE_RETRY:
            return tick_repetition(instance, index, status);

        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR:
            if (node->data.composite.policy == BREEZE_COMPOSITE_REACTIVE) {
                return tick_reactive_composite(
                    instance,
                    index,
                    node->type == BREEZE_NODE_SEQUENCE ? BREEZE_SUCCESS : BREEZE_FAILURE,
                    status
                );
            }
            return tick_memory_composite(
                instance,
                index,
                node->type == BREEZE_NODE_SEQUENCE ? BREEZE_SUCCESS : BREEZE_FAILURE,
                status
            );

        case BREEZE_NODE_PARALLEL:
            return tick_parallel(instance, index, status);

        default:
            return tick_extended_decorator(instance, index, status);
    }
}

#ifdef BREEZE_ENABLE_TRACE
static breeze_error_t tick_node(
    breeze_instance_t* instance,
    breeze_node_index_t index,
    breeze_status_t* status
)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = index);
    const breeze_error_t error = tick_node_impl(instance, index, status);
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
    const breeze_error_t error = tick_node(instance, 0, &result);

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
