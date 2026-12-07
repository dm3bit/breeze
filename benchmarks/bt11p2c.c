// SPDX-License-Identifier: MIT
/* Experimental only. Standard leaf implementations below are copied from the
 * fingerprinted src/std.c, not an alternative behavior contract. */
#include "bt11p2c.h"
#include "bt11p2_specialized.h"
#include "bt106_guard_model.h"
#include "runtime.h"
#include "trace.h"
#include <math.h>

breeze_tree_t* bt11p2b_create_tree(void) { return create_tree(true); }

typedef struct {
    double started;
    double previous;
    double duration;
    bool initialized;
} wait_state_t;

static bool ref_valid_number(double value)
{
    return isfinite(value) && value >= 0.0;
}

static double ref_unit_random(breeze_std_random_fn random, void* context, const void* parameters)
{
    return (double)random(context, parameters) * 0x1p-32;
}

static breeze_status_t ref_wait_until(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t ref_wait_while(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_RUNNING : BREEZE_SUCCESS;
}

static bool ref_random_chance(void* context, const void* parameters)
{
    const breeze_std_random_chance_t* config = parameters;
    if (config->probability == 0.0) {
        return false;
    }
    if (config->probability == 1.0) {
        return true;
    }
    return ref_unit_random(config->random, context, config->parameters) < config->probability;
}

static void ref_enter_wait(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(wait_state_t*)state = (wait_state_t){0};
}

static breeze_status_t ref_advance_wait(wait_state_t* state, double now)
{
    if (!ref_valid_number(now) || now < state->previous) {
        return BREEZE_FAILURE;
    }
    state->previous = now;
    return now - state->started >= state->duration ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t ref_wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_wait_time_t* config = parameters;
    wait_state_t* state = memory;
    const double now = config->clock(context, config->parameters);
    if (!state->initialized) {
        if (!ref_valid_number(now)) {
            return BREEZE_FAILURE;
        }
        *state = (wait_state_t){.started = now, .previous = now,
            .duration = config->duration, .initialized = true};
    }
    return ref_advance_wait(state, now);
}

static breeze_status_t ref_random_wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_random_wait_time_t* config = parameters;
    wait_state_t* state = memory;
    const double now = config->clock(context, config->clock_parameters);
    if (!state->initialized) {
        if (!ref_valid_number(now)) {
            return BREEZE_FAILURE;
        }
        double duration = config->minimum;
        if (config->minimum != config->maximum) {
            const double u = ref_unit_random(config->random, context, config->random_parameters);
            duration += (config->maximum - config->minimum) * u;
            if (duration > config->maximum) {
                duration = config->maximum;
            }
        }
        *state = (wait_state_t){.started = now, .previous = now,
            .duration = duration, .initialized = true};
    }
    return ref_advance_wait(state, now);
}


static const breeze_std_predicate_t predicate_animation = {.predicate=animation_done};
static const breeze_std_predicate_t predicate_blocked = {.predicate=blocked};
static const breeze_std_wait_time_t recovery_config = {.duration=.5,.clock=clock_seconds};
static const breeze_std_random_wait_time_t pause_config = {.minimum=1.,.maximum=3.,.clock=clock_seconds,.random=wait_random};
static const breeze_std_random_chance_t chance_config = {.probability=.3,.random=chance_random};
static inline breeze_error_t known_action(
    breeze_instance_t* instance, const breeze_node_t* node,
    size_t index, breeze_action_enter_fn on_enter, breeze_action_tick_fn on_tick,
    breeze_action_exit_fn on_exit, const void* parameters, breeze_status_t* status)
{
    (void)index;
    breeze_action_state_t* state = breeze_instance_state(instance, node->state_offset);
    void* user_state = breeze_instance_state(instance, node->data.action.user_state_offset);
    if (!state->active) {
        state->active = true;
        BREEZE_TRACE(instance, .kind=BREEZE_TRACE_ACTION_ENTER, .index=index);
        if (on_enter) on_enter(instance->context, parameters, user_state);
    }
    const breeze_status_t result = on_tick(instance->context, parameters, user_state);
    if (result == BREEZE_SUCCESS || result == BREEZE_FAILURE) {
        const breeze_exit_reason_t reason = result == BREEZE_SUCCESS ? BREEZE_EXIT_SUCCESS : BREEZE_EXIT_FAILURE;
        state->active = false;
        if (on_exit) on_exit(instance->context, parameters, user_state, reason);
        BREEZE_TRACE(instance, .kind=BREEZE_TRACE_ACTION_EXIT, .index=index, .reason=reason);
    } else if (result != BREEZE_RUNNING) return BREEZE_ERROR_INVALID_STATUS;
    *status = result;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t a_node_0(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_1(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_2(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_3(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_4(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_5(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_6(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_7(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_8(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_9(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_10(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_11(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_12(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_13(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_14(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_15(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_16(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_17(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_18(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_19(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_20(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_21(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_22(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_23(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_24(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_25(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_26(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_27(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_28(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_29(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_30(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t a_node_31(breeze_instance_t* instance, breeze_status_t* status);

static breeze_error_t a_impl_31(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[31], 31, enter, tick, leave, instance->tree->nodes[31].data.action.desc.parameters, status);
}

static breeze_error_t a_node_31(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 31);
    const breeze_error_t error = a_impl_31(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 31, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_30(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[30], 30, enter, tick, leave, instance->tree->nodes[30].data.action.desc.parameters, status);
}

static breeze_error_t a_node_30(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 30);
    const breeze_error_t error = a_impl_30(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 30, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_29(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[29], 29, ref_enter_wait, ref_random_wait_time, NULL, instance->tree->nodes[29].data.action.desc.parameters, status);
}

static breeze_error_t a_node_29(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 29);
    const breeze_error_t error = a_impl_29(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 29, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_28(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[28], 28, NULL, ref_wait_while, NULL, instance->tree->nodes[28].data.action.desc.parameters, status);
}

static breeze_error_t a_node_28(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 28);
    const breeze_error_t error = a_impl_28(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 28, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_27(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[27], 27, enter, tick, leave, instance->tree->nodes[27].data.action.desc.parameters, status);
}

static breeze_error_t a_node_27(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 27);
    const breeze_error_t error = a_impl_27(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 27, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_26(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[26], 26, enter, tick, leave, instance->tree->nodes[26].data.action.desc.parameters, status);
}

static breeze_error_t a_node_26(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 26);
    const breeze_error_t error = a_impl_26(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 26, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_25(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = a_node_26(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t a_node_25(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 25);
    const breeze_error_t error = a_impl_25(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 25, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_24(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[24];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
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
    const breeze_error_t error = a_node_25(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t a_node_24(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 24);
    const breeze_error_t error = a_impl_24(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 24, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_23(breeze_instance_t* instance, breeze_status_t* status)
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
    error = a_node_24(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 24u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_27:
    error = a_node_27(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 27u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_28:
    error = a_node_28(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 28u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_29:
    error = a_node_29(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 29u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_30:
    error = a_node_30(instance, &result);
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

static breeze_error_t a_node_23(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 23);
    const breeze_error_t error = a_impl_23(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 23, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_22(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = a_node_23(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_FAILURE : BREEZE_RUNNING;
    return error;
}

static breeze_error_t a_node_22(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 22);
    const breeze_error_t error = a_impl_22(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 22, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_21(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[21], 21, enter, tick, leave, instance->tree->nodes[21].data.action.desc.parameters, status);
}

static breeze_error_t a_node_21(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 21);
    const breeze_error_t error = a_impl_21(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 21, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_20(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = a_node_21(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t a_node_20(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 20);
    const breeze_error_t error = a_impl_20(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 20, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_19(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[19];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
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
    const breeze_error_t error = a_node_20(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t a_node_19(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 19);
    const breeze_error_t error = a_impl_19(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 19, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_18(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = remembered(instance->context, instance->tree->nodes[18].data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t a_node_18(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 18);
    const breeze_error_t error = a_impl_18(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 18, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_17(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[17].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = a_node_18(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 18u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 18u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_19(instance, &result);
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

static breeze_error_t a_node_17(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 17);
    const breeze_error_t error = a_impl_17(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 17, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_16(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[16], 16, ref_enter_wait, ref_wait_time, NULL, instance->tree->nodes[16].data.action.desc.parameters, status);
}

static breeze_error_t a_node_16(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 16);
    const breeze_error_t error = a_impl_16(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 16, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_15(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[15], 15, enter, tick, leave, instance->tree->nodes[15].data.action.desc.parameters, status);
}

static breeze_error_t a_node_15(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 15);
    const breeze_error_t error = a_impl_15(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 15, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_14(breeze_instance_t* instance, breeze_status_t* status)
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
    error = a_node_15(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 15u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_16:
    error = a_node_16(instance, &result);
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

static breeze_error_t a_node_14(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 14);
    const breeze_error_t error = a_impl_14(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 14, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_13(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[13], 13, enter, tick, leave, instance->tree->nodes[13].data.action.desc.parameters, status);
}

static breeze_error_t a_node_13(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 13);
    const breeze_error_t error = a_impl_13(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 13, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_12(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[12], 12, NULL, ref_wait_until, NULL, instance->tree->nodes[12].data.action.desc.parameters, status);
}

static breeze_error_t a_node_12(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 12);
    const breeze_error_t error = a_impl_12(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 12, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_11(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[11], 11, enter, tick, leave, instance->tree->nodes[11].data.action.desc.parameters, status);
}

static breeze_error_t a_node_11(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 11);
    const breeze_error_t error = a_impl_11(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 11, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_10(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = ref_random_chance(instance->context, instance->tree->nodes[10].data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t a_node_10(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 10);
    const breeze_error_t error = a_impl_10(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 10, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_9(breeze_instance_t* instance, breeze_status_t* status)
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
    error = a_node_10(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 10u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_11:
    error = a_node_11(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 11u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_12:
    error = a_node_12(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 12u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_13:
    error = a_node_13(instance, &result);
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

static breeze_error_t a_node_9(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 9);
    const breeze_error_t error = a_impl_9(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 9, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_8(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[8];
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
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
    const breeze_error_t error = a_node_9(instance, status);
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

static breeze_error_t a_node_8(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 8);
    const breeze_error_t error = a_impl_8(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 8, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_7(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[7].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = a_node_8(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 8u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 8u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_14(instance, &result);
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

static breeze_error_t a_node_7(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 7);
    const breeze_error_t error = a_impl_7(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 7, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_6(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = visible(instance->context, instance->tree->nodes[6].data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t a_node_6(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 6);
    const breeze_error_t error = a_impl_6(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 6, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_5(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[5].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = a_node_6(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 6u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 6u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_7(instance, &result);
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

static breeze_error_t a_node_5(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 5);
    const breeze_error_t error = a_impl_5(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 5, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_4(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[4], 4, enter, tick, leave, instance->tree->nodes[4].data.action.desc.parameters, status);
}

static breeze_error_t a_node_4(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 4);
    const breeze_error_t error = a_impl_4(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 4, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_3(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[3];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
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
    const breeze_error_t error = a_node_4(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t a_node_3(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 3);
    const breeze_error_t error = a_impl_3(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 3, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_2(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = critical(instance->context, instance->tree->nodes[2].data.condition.parameters) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t a_node_2(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 2);
    const breeze_error_t error = a_impl_2(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 2, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_1(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[1].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = a_node_2(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 2u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 2u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_3(instance, &result);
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

static breeze_error_t a_node_1(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 1);
    const breeze_error_t error = a_impl_1(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 1, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t a_impl_0(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[0].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = a_node_1(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 1u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 1u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_5(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 5u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 5u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_17(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 17u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 17u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_22(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 22u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 22u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = a_node_31(instance, &result);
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

static breeze_error_t a_node_0(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 0);
    const breeze_error_t error = a_impl_0(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 0, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

breeze_error_t bt11p2b_tick_a(breeze_instance_t* instance, breeze_status_t* status)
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
    const breeze_error_t error = a_node_0(instance, &result);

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

static breeze_error_t b_node_0(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_1(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_2(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_3(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_4(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_5(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_6(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_7(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_8(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_9(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_10(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_11(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_12(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_13(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_14(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_15(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_16(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_17(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_18(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_19(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_20(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_21(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_22(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_23(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_24(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_25(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_26(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_27(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_28(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_29(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_30(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t b_node_31(breeze_instance_t* instance, breeze_status_t* status);

static breeze_error_t b_impl_31(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[31], 31, enter, tick, leave, &(const action_t){IDLE}, status);
}

static breeze_error_t b_node_31(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 31);
    const breeze_error_t error = b_impl_31(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 31, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_30(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[30], 30, enter, tick, leave, &(const action_t){PATROL_DONE}, status);
}

static breeze_error_t b_node_30(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 30);
    const breeze_error_t error = b_impl_30(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 30, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_29(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[29], 29, ref_enter_wait, ref_random_wait_time, NULL, &pause_config, status);
}

static breeze_error_t b_node_29(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 29);
    const breeze_error_t error = b_impl_29(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 29, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_28(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[28], 28, NULL, ref_wait_while, NULL, &predicate_blocked, status);
}

static breeze_error_t b_node_28(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 28);
    const breeze_error_t error = b_impl_28(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 28, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_27(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[27], 27, enter, tick, leave, &(const action_t){MOVE}, status);
}

static breeze_error_t b_node_27(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 27);
    const breeze_error_t error = b_impl_27(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 27, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_26(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[26], 26, enter, tick, leave, &(const action_t){PATH}, status);
}

static breeze_error_t b_node_26(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 26);
    const breeze_error_t error = b_impl_26(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 26, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_25(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = b_node_26(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t b_node_25(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 25);
    const breeze_error_t error = b_impl_25(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 25, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_24(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[24];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
        instance->context, NULL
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
    if (now - state->started >= 2.0) {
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
    const breeze_error_t error = b_node_25(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t b_node_24(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 24);
    const breeze_error_t error = b_impl_24(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 24, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_23(breeze_instance_t* instance, breeze_status_t* status)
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
    error = b_node_24(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 24u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_27:
    error = b_node_27(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 27u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_28:
    error = b_node_28(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 28u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_29:
    error = b_node_29(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 29u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_30:
    error = b_node_30(instance, &result);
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

static breeze_error_t b_node_23(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 23);
    const breeze_error_t error = b_impl_23(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 23, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_22(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = b_node_23(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_FAILURE : BREEZE_RUNNING;
    return error;
}

static breeze_error_t b_node_22(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 22);
    const breeze_error_t error = b_impl_22(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 22, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_21(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[21], 21, enter, tick, leave, &(const action_t){SEARCH}, status);
}

static breeze_error_t b_node_21(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 21);
    const breeze_error_t error = b_impl_21(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 21, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_20(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = b_node_21(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t b_node_20(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 20);
    const breeze_error_t error = b_impl_20(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 20, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_19(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[19];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
        instance->context, NULL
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
    if (now - state->started >= 8.0) {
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
    const breeze_error_t error = b_node_20(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t b_node_19(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 19);
    const breeze_error_t error = b_impl_19(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 19, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_18(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = remembered(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t b_node_18(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 18);
    const breeze_error_t error = b_impl_18(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 18, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_17(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[17].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = b_node_18(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 18u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 18u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_19(instance, &result);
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

static breeze_error_t b_node_17(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 17);
    const breeze_error_t error = b_impl_17(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 17, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_16(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[16], 16, ref_enter_wait, ref_wait_time, NULL, &recovery_config, status);
}

static breeze_error_t b_node_16(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 16);
    const breeze_error_t error = b_impl_16(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 16, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_15(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[15], 15, enter, tick, leave, &(const action_t){NORMAL}, status);
}

static breeze_error_t b_node_15(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 15);
    const breeze_error_t error = b_impl_15(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 15, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_14(breeze_instance_t* instance, breeze_status_t* status)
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
    error = b_node_15(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 15u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_16:
    error = b_node_16(instance, &result);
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

static breeze_error_t b_node_14(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 14);
    const breeze_error_t error = b_impl_14(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 14, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_13(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[13], 13, enter, tick, leave, &(const action_t){SPECIAL_DONE}, status);
}

static breeze_error_t b_node_13(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 13);
    const breeze_error_t error = b_impl_13(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 13, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_12(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[12], 12, NULL, ref_wait_until, NULL, &predicate_animation, status);
}

static breeze_error_t b_node_12(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 12);
    const breeze_error_t error = b_impl_12(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 12, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_11(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[11], 11, enter, tick, leave, &(const action_t){SPECIAL_START}, status);
}

static breeze_error_t b_node_11(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 11);
    const breeze_error_t error = b_impl_11(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 11, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_10(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = ref_random_chance(instance->context, &chance_config) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t b_node_10(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 10);
    const breeze_error_t error = b_impl_10(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 10, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_9(breeze_instance_t* instance, breeze_status_t* status)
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
    error = b_node_10(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 10u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_11:
    error = b_node_11(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 11u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_12:
    error = b_node_12(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 12u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_13:
    error = b_node_13(instance, &result);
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

static breeze_error_t b_node_9(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 9);
    const breeze_error_t error = b_impl_9(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 9, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_8(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[8];
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
        instance->context, NULL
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
        if (now - state->started < 5.0) {
            *status = BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;
        }
        *state = (breeze_cooldown_time_state_t) {0};
    }
    const breeze_error_t error = b_node_9(instance, status);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }
    state->previous = now;
    state->running = *status == BREEZE_RUNNING;
    if (*status == BREEZE_SUCCESS && 5.0 > 0.0) {
        state->started = now;
        state->cooling = true;
    } else if (!state->running) {
        *state = (breeze_cooldown_time_state_t) {0};
    }
    return BREEZE_ERROR_NONE;
}

static breeze_error_t b_node_8(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 8);
    const breeze_error_t error = b_impl_8(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 8, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_7(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[7].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = b_node_8(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 8u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 8u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_14(instance, &result);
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

static breeze_error_t b_node_7(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 7);
    const breeze_error_t error = b_impl_7(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 7, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_6(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = visible(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t b_node_6(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 6);
    const breeze_error_t error = b_impl_6(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 6, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_5(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[5].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = b_node_6(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 6u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 6u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_7(instance, &result);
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

static breeze_error_t b_node_5(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 5);
    const breeze_error_t error = b_impl_5(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 5, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_4(breeze_instance_t* instance, breeze_status_t* status)
{
    return known_action(instance, &instance->tree->nodes[4], 4, enter, tick, leave, &(const action_t){RETREAT}, status);
}

static breeze_error_t b_node_4(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 4);
    const breeze_error_t error = b_impl_4(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 4, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_3(breeze_instance_t* instance, breeze_status_t* status)
{
    const breeze_node_t* node = &instance->tree->nodes[3];
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, node->state_offset);
    const double now = clock_seconds(
        instance->context, NULL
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
    if (now - state->started >= 1.0) {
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
    const breeze_error_t error = b_node_4(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t b_node_3(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 3);
    const breeze_error_t error = b_impl_3(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 3, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_2(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = critical(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t b_node_2(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 2);
    const breeze_error_t error = b_impl_2(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 2, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_1(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[1].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = b_node_2(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 2u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 2u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_3(instance, &result);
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

static breeze_error_t b_node_1(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 1);
    const breeze_error_t error = b_impl_1(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 1, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t b_impl_0(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, instance->tree->nodes[0].state_offset);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = b_node_1(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 1u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 1u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_5(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 5u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 5u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_17(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 17u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 17u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_22(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 22u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 22u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = b_node_31(instance, &result);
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

static breeze_error_t b_node_0(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 0);
    const breeze_error_t error = b_impl_0(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 0, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

breeze_error_t bt11p2b_tick_b(breeze_instance_t* instance, breeze_status_t* status)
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
    const breeze_error_t error = b_node_0(instance, &result);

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

static bool same_parameters(size_t i, const void* a, const void* b)
{
    if (!a || !b) return a == b;
    switch (i) {
    case 10: {
        const breeze_std_random_chance_t* x=a; const breeze_std_random_chance_t* y=b;
        return x->probability==y->probability && x->random==y->random && x->parameters==y->parameters;
    }
    case 12: case 28: {
        const breeze_std_predicate_t* x=a; const breeze_std_predicate_t* y=b;
        return x->predicate==y->predicate && x->parameters==y->parameters;
    }
    case 16: {
        const breeze_std_wait_time_t* x=a; const breeze_std_wait_time_t* y=b;
        return x->duration==y->duration && x->clock==y->clock && x->parameters==y->parameters;
    }
    case 29: {
        const breeze_std_random_wait_time_t* x=a; const breeze_std_random_wait_time_t* y=b;
        return x->minimum==y->minimum && x->maximum==y->maximum && x->clock==y->clock &&
            x->clock_parameters==y->clock_parameters && x->random==y->random && x->random_parameters==y->random_parameters;
    }
    case 4: case 11: case 13: case 15: case 21: case 26: case 27: case 30: case 31:
        return *(const action_t*)a==*(const action_t*)b;
    default: return false;
    }
}
static bool same_definition(const breeze_tree_t* a, const breeze_tree_t* b)
{
    if (a->instance_memory_size!=b->instance_memory_size || a->instance_memory_alignment!=b->instance_memory_alignment ||
        !a->owned_parameters || a->owned_parameters->count!=b->owned_parameters->count) return false;
    for (size_t k=0;k<b->owned_parameters->count;++k) {
        if (a->owned_parameters->entries[k].index!=b->owned_parameters->entries[k].index ||
            a->owned_parameters->entries[k].size!=b->owned_parameters->entries[k].size) return false;
    }
    for (size_t i=0;i<32;++i) {
        const breeze_node_t* x=&a->nodes[i]; const breeze_node_t* y=&b->nodes[i];
        if (x->state_offset!=y->state_offset) return false;
        switch (x->type) {
        case BREEZE_NODE_ACTION: {
            const breeze_action_desc_t* p=&x->data.action.desc; const breeze_action_desc_t* q=&y->data.action.desc;
            if (p->enter!=q->enter || p->tick!=q->tick || p->exit!=q->exit || p->state_size!=q->state_size ||
                p->state_alignment!=q->state_alignment || x->data.action.user_state_offset!=y->data.action.user_state_offset ||
                !same_parameters(i,p->parameters,q->parameters)) return false;
            break;
        }
        case BREEZE_NODE_CONDITION:
            if (x->data.condition.callback!=y->data.condition.callback || !same_parameters(i,x->data.condition.parameters,y->data.condition.parameters)) return false;
            break;
        case BREEZE_NODE_TIMEOUT_TIME:
            if (x->data.timeout_time.duration!=y->data.timeout_time.duration || x->data.timeout_time.clock!=y->data.timeout_time.clock || x->data.timeout_time.parameters!=y->data.timeout_time.parameters) return false;
            break;
        case BREEZE_NODE_COOLDOWN_TIME:
            if (x->data.cooldown_time.duration!=y->data.cooldown_time.duration || x->data.cooldown_time.clock!=y->data.cooldown_time.clock || x->data.cooldown_time.parameters!=y->data.cooldown_time.parameters) return false;
            break;
        default: break;
        }
    }
    return true;
}
bool bt11p2b_compatible(const breeze_tree_t* tree)
{
    if (!bt11p2_compatible(tree)) return false;
    breeze_tree_t* reference=bt11p2b_create_tree();
    if (!reference) return false;
    const bool ok=same_definition(tree,reference);
    breeze_tree_destroy(reference);
    return ok;
}

#include "bt11p2c_offsets.inc"
