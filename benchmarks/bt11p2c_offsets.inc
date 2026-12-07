// SPDX-License-Identifier: MIT
/* BT11P.2c: fixed layout reference; included in bt11p2b.c. */
static inline breeze_error_t offset_action(
    breeze_instance_t* instance, size_t state_offset, size_t user_offset,
    size_t index, breeze_action_enter_fn on_enter, breeze_action_tick_fn on_tick,
    breeze_action_exit_fn on_exit, const void* parameters, breeze_status_t* status)
{
    (void)index;
    breeze_action_state_t* state = breeze_instance_state(instance, state_offset);
    void* user_state = breeze_instance_state(instance, user_offset);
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

static breeze_error_t c_node_0(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_1(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_2(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_3(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_4(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_5(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_6(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_7(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_8(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_9(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_10(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_11(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_12(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_13(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_14(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_15(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_16(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_17(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_18(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_19(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_20(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_21(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_22(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_23(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_24(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_25(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_26(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_27(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_28(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_29(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_30(breeze_instance_t* instance, breeze_status_t* status);
static breeze_error_t c_node_31(breeze_instance_t* instance, breeze_status_t* status);

static breeze_error_t c_impl_31(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 225, BREEZE_INVALID_STATE_OFFSET, 31, enter, tick, leave, &(const action_t){IDLE}, status);
}

static breeze_error_t c_node_31(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 31);
    const breeze_error_t error = c_impl_31(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 31, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_30(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 224, BREEZE_INVALID_STATE_OFFSET, 30, enter, tick, leave, &(const action_t){PATROL_DONE}, status);
}

static breeze_error_t c_node_30(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 30);
    const breeze_error_t error = c_impl_30(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 30, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_29(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 187, 192, 29, ref_enter_wait, ref_random_wait_time, NULL, &pause_config, status);
}

static breeze_error_t c_node_29(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 29);
    const breeze_error_t error = c_impl_29(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 29, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_28(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 186, BREEZE_INVALID_STATE_OFFSET, 28, NULL, ref_wait_while, NULL, &predicate_blocked, status);
}

static breeze_error_t c_node_28(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 28);
    const breeze_error_t error = c_impl_28(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 28, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_27(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 185, BREEZE_INVALID_STATE_OFFSET, 27, enter, tick, leave, &(const action_t){MOVE}, status);
}

static breeze_error_t c_node_27(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 27);
    const breeze_error_t error = c_impl_27(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 27, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_26(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 184, BREEZE_INVALID_STATE_OFFSET, 26, enter, tick, leave, &(const action_t){PATH}, status);
}

static breeze_error_t c_node_26(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 26);
    const breeze_error_t error = c_impl_26(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 26, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_25(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = c_node_26(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t c_node_25(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 25);
    const breeze_error_t error = c_impl_25(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 25, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_24(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, 160);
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
    const breeze_error_t error = c_node_25(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t c_node_24(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 24);
    const breeze_error_t error = c_impl_24(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 24, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_23(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 156);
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
    error = c_node_24(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 24u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_27:
    error = c_node_27(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 27u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_28:
    error = c_node_28(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 28u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_29:
    error = c_node_29(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 29u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_30:
    error = c_node_30(instance, &result);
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

static breeze_error_t c_node_23(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 23);
    const breeze_error_t error = c_impl_23(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 23, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_22(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = c_node_23(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_FAILURE : BREEZE_RUNNING;
    return error;
}

static breeze_error_t c_node_22(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 22);
    const breeze_error_t error = c_impl_22(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 22, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_21(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 152, BREEZE_INVALID_STATE_OFFSET, 21, enter, tick, leave, &(const action_t){SEARCH}, status);
}

static breeze_error_t c_node_21(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 21);
    const breeze_error_t error = c_impl_21(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 21, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_20(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = c_node_21(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t c_node_20(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 20);
    const breeze_error_t error = c_impl_20(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 20, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_19(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, 128);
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
    const breeze_error_t error = c_node_20(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t c_node_19(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 19);
    const breeze_error_t error = c_impl_19(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 19, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_18(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = remembered(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t c_node_18(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 18);
    const breeze_error_t error = c_impl_18(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 18, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_17(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 120);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = c_node_18(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 18u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 18u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_19(instance, &result);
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

static breeze_error_t c_node_17(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 17);
    const breeze_error_t error = c_impl_17(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 17, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_16(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 85, 88, 16, ref_enter_wait, ref_wait_time, NULL, &recovery_config, status);
}

static breeze_error_t c_node_16(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 16);
    const breeze_error_t error = c_impl_16(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 16, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_15(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 84, BREEZE_INVALID_STATE_OFFSET, 15, enter, tick, leave, &(const action_t){NORMAL}, status);
}

static breeze_error_t c_node_15(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 15);
    const breeze_error_t error = c_impl_15(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 15, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_14(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 80);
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
    error = c_node_15(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 15u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_16:
    error = c_node_16(instance, &result);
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

static breeze_error_t c_node_14(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 14);
    const breeze_error_t error = c_impl_14(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 14, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_13(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 78, BREEZE_INVALID_STATE_OFFSET, 13, enter, tick, leave, &(const action_t){SPECIAL_DONE}, status);
}

static breeze_error_t c_node_13(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 13);
    const breeze_error_t error = c_impl_13(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 13, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_12(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 77, BREEZE_INVALID_STATE_OFFSET, 12, NULL, ref_wait_until, NULL, &predicate_animation, status);
}

static breeze_error_t c_node_12(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 12);
    const breeze_error_t error = c_impl_12(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 12, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_11(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 76, BREEZE_INVALID_STATE_OFFSET, 11, enter, tick, leave, &(const action_t){SPECIAL_START}, status);
}

static breeze_error_t c_node_11(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 11);
    const breeze_error_t error = c_impl_11(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 11, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_10(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = ref_random_chance(instance->context, &chance_config) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t c_node_10(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 10);
    const breeze_error_t error = c_impl_10(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 10, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_9(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 72);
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
    error = c_node_10(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 10u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_11:
    error = c_node_11(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 11u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_12:
    error = c_node_12(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        state->running_child = result == BREEZE_RUNNING ? 12u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_13:
    error = c_node_13(instance, &result);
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

static breeze_error_t c_node_9(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 9);
    const breeze_error_t error = c_impl_9(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 9, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_8(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_cooldown_time_state_t* state = breeze_instance_state(instance, 48);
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
    const breeze_error_t error = c_node_9(instance, status);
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

static breeze_error_t c_node_8(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 8);
    const breeze_error_t error = c_impl_8(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 8, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_7(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 40);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = c_node_8(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 8u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 8u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_14(instance, &result);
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

static breeze_error_t c_node_7(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 7);
    const breeze_error_t error = c_impl_7(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 7, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_6(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = visible(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t c_node_6(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 6);
    const breeze_error_t error = c_impl_6(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 6, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_5(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 36);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = c_node_6(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 6u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 6u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_7(instance, &result);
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

static breeze_error_t c_node_5(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 5);
    const breeze_error_t error = c_impl_5(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 5, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_4(breeze_instance_t* instance, breeze_status_t* status)
{
    return offset_action(instance, 32, BREEZE_INVALID_STATE_OFFSET, 4, enter, tick, leave, &(const action_t){RETREAT}, status);
}

static breeze_error_t c_node_4(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 4);
    const breeze_error_t error = c_impl_4(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 4, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_3(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_timeout_time_state_t* state = breeze_instance_state(instance, 8);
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
    const breeze_error_t error = c_node_4(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        *state = (breeze_timeout_time_state_t) {0};
    }
    return error;
}

static breeze_error_t c_node_3(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 3);
    const breeze_error_t error = c_impl_3(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 3, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_2(breeze_instance_t* instance, breeze_status_t* status)
{
    *status = critical(instance->context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t c_node_2(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 2);
    const breeze_error_t error = c_impl_2(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 2, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_1(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 4);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = c_node_2(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 2u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 2u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_3(instance, &result);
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

static breeze_error_t c_node_1(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 1);
    const breeze_error_t error = c_impl_1(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 1, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t c_impl_0(breeze_instance_t* instance, breeze_status_t* status)
{
    breeze_composite_state_t* state = breeze_instance_state(instance, 0);
    const breeze_node_index_t previous = state->running_child;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = c_node_1(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 1u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 1u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_5(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 5u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 5u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_17(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 17u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 17u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_22(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != BREEZE_INVALID_NODE_INDEX && 22u < previous) breeze_runtime_abort_subtree(instance, previous);
        state->running_child = result == BREEZE_RUNNING ? 22u : BREEZE_INVALID_NODE_INDEX;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = c_node_31(instance, &result);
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

static breeze_error_t c_node_0(breeze_instance_t* instance, breeze_status_t* status)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 0);
    const breeze_error_t error = c_impl_0(instance, status);
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 0, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

breeze_error_t bt11p2c_tick(breeze_instance_t* instance, breeze_status_t* status)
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
    const breeze_error_t error = c_node_0(instance, &result);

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

bool bt11p2c_compatible(const breeze_tree_t* tree)
{
    static const size_t expected[32] = {0, 4, BREEZE_INVALID_STATE_OFFSET, 8, 32, 36, BREEZE_INVALID_STATE_OFFSET, 40, 48, 72, BREEZE_INVALID_STATE_OFFSET, 76, 77, 78, 80, 84, 85, 120, BREEZE_INVALID_STATE_OFFSET, 128, BREEZE_INVALID_STATE_OFFSET, 152, BREEZE_INVALID_STATE_OFFSET, 156, 160, BREEZE_INVALID_STATE_OFFSET, 184, 185, 186, 187, 224, 225};
    if (!bt11p2b_compatible(tree) || tree->instance_memory_size != 226 || tree->instance_memory_alignment != 8) return false;
    for (size_t i=0; i<32; ++i) {
        if (tree->nodes[i].state_offset != expected[i]) return false;
        if (tree->nodes[i].type == BREEZE_NODE_ACTION &&
            tree->nodes[i].data.action.user_state_offset != (i==16 ? 88u : i==29 ? 192u : BREEZE_INVALID_STATE_OFFSET)) return false;
    }
    return true;
}
