// SPDX-License-Identifier: MIT
/* Experimental fixed-topology executor, not a public Breeze API. */
#include "bt11p2_specialized.h"
#include "runtime.h"
#include "action.h"
#include <math.h>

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

static breeze_error_t node_0(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_1(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_2(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_3(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_4(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_5(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_6(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_7(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_8(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_9(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_10(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_11(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_12(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_13(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_14(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_15(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_16(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_17(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_18(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_19(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_20(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_21(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_22(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_23(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_24(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_25(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_26(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_27(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_28(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_29(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_30(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t node_31(breeze_instance_t* instance, breeze_status_t* status);

static breeze_error_t impl_31(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[31], status);
}

static breeze_error_t node_31(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 31);
    const breeze_error_t error = impl_31(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 31, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_30(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[30], status);
}

static breeze_error_t node_30(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 30);
    const breeze_error_t error = impl_30(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 30, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_29(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[29], status);
}

static breeze_error_t node_29(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 29);
    const breeze_error_t error = impl_29(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 29, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_28(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[28], status);
}

static breeze_error_t node_28(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 28);
    const breeze_error_t error = impl_28(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 28, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_27(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[27], status);
}

static breeze_error_t node_27(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 27);
    const breeze_error_t error = impl_27(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 27, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_26(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[26], status);
}

static breeze_error_t node_26(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 26);
    const breeze_error_t error = impl_26(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 26, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_25(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = node_26(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t node_25(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 25);
    const breeze_error_t error = impl_25(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 25, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_24(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[24];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.timeout_time.clock(
        instance->context, node->data.timeout_time.parameters
    );
    if (!isfinite(now) || now < 0.0 || (state->active && now < state->previous)) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, 25);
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
            breeze_runtime_abort_subtree(instance, 25);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    state->active = true;
    state->previous = now;
    const breeze_error_t error = node_25(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t node_24(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 24);
    const breeze_error_t error = impl_24(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 24, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_23(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[23].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case BREEZE_INVALID_NODE_INDEX: break;
        case 24: goto child_24;
        case 27: goto child_27;
        case 28: goto child_28;
        case 29: goto child_29;
        case 30: goto child_30;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_24:
    error = node_24(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 24u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_27:
    error = node_27(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 27u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_28:
    error = node_28(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 28u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_29:
    error = node_29(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 29u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_30:
    error = node_30(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 30u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_23(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 23);
    const breeze_error_t error = impl_23(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 23, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_22(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = node_23(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_FAILURE : BREEZE_RUNNING;
    return error;
}

static breeze_error_t node_22(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 22);
    const breeze_error_t error = impl_22(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 22, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_21(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[21], status);
}

static breeze_error_t node_21(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 21);
    const breeze_error_t error = impl_21(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 21, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_20(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = node_21(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t node_20(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 20);
    const breeze_error_t error = impl_20(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 20, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_19(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[19];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.timeout_time.clock(
        instance->context, node->data.timeout_time.parameters
    );
    if (!isfinite(now) || now < 0.0 || (state->active && now < state->previous)) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, 20);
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
            breeze_runtime_abort_subtree(instance, 20);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    state->active = true;
    state->previous = now;
    const breeze_error_t error = node_20(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t node_19(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 19);
    const breeze_error_t error = impl_19(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 19, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_18(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[18];
    *status = node->data.condition.callback(instance->context, node->data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_18(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 18);
    const breeze_error_t error = impl_18(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 18, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_17(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[17].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = node_18(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 18u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 18u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_19(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 19u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 19u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_17(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 17);
    const breeze_error_t error = impl_17(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 17, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_16(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[16], status);
}

static breeze_error_t node_16(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 16);
    const breeze_error_t error = impl_16(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 16, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_15(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[15], status);
}

static breeze_error_t node_15(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 15);
    const breeze_error_t error = impl_15(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 15, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_14(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[14].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case BREEZE_INVALID_NODE_INDEX: break;
        case 15: goto child_15;
        case 16: goto child_16;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_15:
    error = node_15(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 15u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_16:
    error = node_16(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 16u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_14(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 14);
    const breeze_error_t error = impl_14(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 14, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_13(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[13], status);
}

static breeze_error_t node_13(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 13);
    const breeze_error_t error = impl_13(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 13, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_12(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[12], status);
}

static breeze_error_t node_12(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 12);
    const breeze_error_t error = impl_12(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 12, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_11(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[11], status);
}

static breeze_error_t node_11(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 11);
    const breeze_error_t error = impl_11(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 11, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_10(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[10];
    *status = node->data.condition.callback(instance->context, node->data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_10(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 10);
    const breeze_error_t error = impl_10(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 10, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_9(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[9].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case BREEZE_INVALID_NODE_INDEX: break;
        case 10: goto child_10;
        case 11: goto child_11;
        case 12: goto child_12;
        case 13: goto child_13;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_10:
    error = node_10(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 10u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_11:
    error = node_11(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 11u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_12:
    error = node_12(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 12u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_13:
    error = node_13(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 13u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_9(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 9);
    const breeze_error_t error = impl_9(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 9, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_8(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[8];
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.cooldown_time.clock(
        instance->context, node->data.cooldown_time.parameters
    );
    if (!isfinite(now) || now < 0.0 ||
        ((state->running || state->cooling) && now < state->previous)) {
        /* Fail closed: a broken clock cannot bypass a completed cooldown. */
        if (state->running) {
            *state = (breeze_cooldown_time_state_t) {0};
            breeze_runtime_abort_subtree(instance, 9);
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
    const breeze_error_t error = node_9(instance, status);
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

static breeze_error_t node_8(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 8);
    const breeze_error_t error = impl_8(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 8, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_7(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[7].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = node_8(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 8u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 8u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_14(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 14u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 14u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_7(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 7);
    const breeze_error_t error = impl_7(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 7, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_6(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[6];
    *status = node->data.condition.callback(instance->context, node->data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_6(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 6);
    const breeze_error_t error = impl_6(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 6, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_5(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[5].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = node_6(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 6u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 6u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_7(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 7u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 7u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_5(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 5);
    const breeze_error_t error = impl_5(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 5, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_4(breeze_instance_t* instance, breeze_status_t* status)
{
    return tick_action(instance, &instance->tree->nodes[4], status);
}

static breeze_error_t node_4(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 4);
    const breeze_error_t error = impl_4(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 4, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_3(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[3];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = node->data.timeout_time.clock(
        instance->context, node->data.timeout_time.parameters
    );
    if (!isfinite(now) || now < 0.0 || (state->active && now < state->previous)) {
        const bool active = state->active;
        *state = (breeze_timeout_time_state_t) {0};
        if (active) {
            breeze_runtime_abort_subtree(instance, 4);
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
            breeze_runtime_abort_subtree(instance, 4);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    state->active = true;
    state->previous = now;
    const breeze_error_t error = node_4(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t node_3(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 3);
    const breeze_error_t error = impl_3(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 3, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_2(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[2];
    *status = node->data.condition.callback(instance->context, node->data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_2(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 2);
    const breeze_error_t error = impl_2(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 2, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_1(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[1].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = node_2(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 2u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 2u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_3(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 3u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 3u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_1(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 1);
    const breeze_error_t error = impl_1(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 1, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t impl_0(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[0].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = node_1(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 1u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 1u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_5(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 5u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 5u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_17(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 17u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 17u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_22(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 22u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 22u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = node_31(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 31u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 31u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    state->running_child = BREEZE_INVALID_NODE_INDEX;
    *status = BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t node_0(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 0);
    const breeze_error_t error = impl_0(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 0, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

bool bt11p2_compatible(const breeze_tree_t* tree)
{
    if (!tree || tree->node_count != 32) return false;
    static const breeze_node_type_t types[] = {
        BREEZE_NODE_SELECTOR,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_CONDITION,
        BREEZE_NODE_TIMEOUT_TIME,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_CONDITION,
        BREEZE_NODE_SELECTOR,
        BREEZE_NODE_COOLDOWN_TIME,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_CONDITION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_CONDITION,
        BREEZE_NODE_TIMEOUT_TIME,
        BREEZE_NODE_REPEAT_UNTIL_FAILURE,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_REPEAT_FOREVER,
        BREEZE_NODE_SEQUENCE,
        BREEZE_NODE_TIMEOUT_TIME,
        BREEZE_NODE_RETRY_UNTIL_SUCCESS,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION,
        BREEZE_NODE_ACTION
    };
    static const unsigned ends[] = {32, 5, 3, 5, 5, 17, 7, 17, 14, 14, 11, 12, 13, 14, 17, 16, 17, 22, 19, 22, 22, 22, 31, 31, 27, 27, 27, 28, 29, 30, 31, 32};
    for (size_t i = 0; i < 32; ++i) {
        if (tree->nodes[i].type != types[i] || tree->nodes[i].subtree_end != ends[i]) return false;
    }
    if (tree->nodes[0].data.composite.policy != BREEZE_COMPOSITE_REACTIVE) return false;
    if (tree->nodes[1].data.composite.policy != BREEZE_COMPOSITE_REACTIVE) return false;
    if (tree->nodes[5].data.composite.policy != BREEZE_COMPOSITE_REACTIVE) return false;
    if (tree->nodes[7].data.composite.policy != BREEZE_COMPOSITE_REACTIVE) return false;
    if (tree->nodes[9].data.composite.policy != BREEZE_COMPOSITE_MEMORY) return false;
    if (tree->nodes[14].data.composite.policy != BREEZE_COMPOSITE_MEMORY) return false;
    if (tree->nodes[17].data.composite.policy != BREEZE_COMPOSITE_REACTIVE) return false;
    if (tree->nodes[23].data.composite.policy != BREEZE_COMPOSITE_MEMORY) return false;
    return true;
}

breeze_error_t bt11p2_tick(breeze_instance_t* instance, breeze_status_t* status)
{
    if (!instance || !status) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }

    instance->busy = true;
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_TICK_BEGIN, .index = BREEZE_TRACE_NO_NODE);
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = node_0(instance, &result);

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
