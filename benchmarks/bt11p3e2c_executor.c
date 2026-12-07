// SPDX-License-Identifier: MIT
/* Experimental V3a: fixed guard, typed compact state. Control flow and leaf
 * implementations derive from the fingerprinted BT11P.2c reference. */
#include "bt11p2d.h"
#include "bt11p2c.h"
#include "bt106_guard_model.h"
#include "instance.h"
#include <string.h>
#include <math.h>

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

/* V9b/V9c retain every typed payload and move only its storage. */
typedef struct {
    double started;
    double previous;
} compact_times_t;

enum { CURSOR_0, CURSOR_1, CURSOR_5, CURSOR_7, CURSOR_9, CURSOR_14, CURSOR_17, CURSOR_23, CURSOR_COUNT };
enum { ACTION_4, ACTION_11, ACTION_12, ACTION_13, ACTION_15, ACTION_16, ACTION_21, ACTION_26, ACTION_27, ACTION_28, ACTION_29, ACTION_30, ACTION_31, ACTION_SLOTS };
enum { TIMER_3, TIMER_19, TIMER_24, TIMER_8, TIMER_COUNT };
#define COMPACT_INVALID_CURSOR UINT8_MAX

#if BT11P3E2C_LAYOUT != 2 && BT11P3E2C_LAYOUT != 3
#error "Select V9b (2) or V9c (3)"
#endif

typedef struct {
#if BT11P3E2C_LAYOUT == 2
    wait_state_t waits[2];
#endif
    _Alignas(8) uint8_t cursors[CURSOR_COUNT];
    bool actions[ACTION_SLOTS];
    bool timeout_active[3];
    bool cooldown_running;
    bool cooldown_cooling;
} compact_state_t;

typedef struct {
    compact_times_t timeouts[3];
    compact_times_t cooldown;
#if BT11P3E2C_LAYOUT == 3
    wait_state_t waits[2];
#endif
} cold_state_t;
#if BT11P3E2C_LAYOUT == 2
_Static_assert(sizeof(compact_state_t) == 96 && sizeof(cold_state_t) == 64, "V9b layout");
#define WAIT_REGION(instance) ((instance)->header.memory)
#else
_Static_assert(sizeof(compact_state_t) == 32 && sizeof(cold_state_t) == 128, "V9c layout");
#define WAIT_REGION(instance) ((instance)->header.cold)
#endif

/* Separate experimental type: never pass it to ordinary Breeze instance APIs.
 * Match the generic header's footprint and retain the state pointer load. */
typedef struct {
    const breeze_tree_t* tree;
    void* context;
    compact_state_t* memory;
    cold_state_t* cold;
    bool busy;
    unsigned char reserved;
#ifdef BREEZE_ENABLE_TRACE
    bt11p2d_trace_fn trace_sink;
    void* trace_context;
#endif
} compact_header_t;

struct bt11p2d_instance {
    compact_header_t header;
    compact_state_t state;
};

_Static_assert(sizeof(compact_header_t) == sizeof(breeze_instance_t) + sizeof(void*), "header size differs");
_Static_assert(offsetof(bt11p2d_instance_t, state) == sizeof(compact_header_t), "state alignment differs");
_Static_assert(sizeof(bt11p2d_instance_t) == sizeof(compact_header_t) + sizeof(compact_state_t), "trailing padding differs");
_Static_assert(sizeof(bt11p2d_instance_t)%_Alignof(cold_state_t)==0, "heap cold alignment");
_Static_assert(sizeof(wait_state_t) == 32, "expected canonical wait payload layout");
_Static_assert(CURSOR_COUNT == 8 && ACTION_SLOTS == 13, "guard node mapping changed");

#ifdef BREEZE_ENABLE_TRACE
static inline void compact_trace(bt11p2d_instance_t* instance, breeze_trace_event_t event)
{
    if (instance->header.trace_sink) {
        instance->header.trace_sink(instance, &event, instance->header.trace_context);
    }
}
#define COMPACT_TRACE(instance, ...) compact_trace((instance), (breeze_trace_event_t){__VA_ARGS__})
#else
#define COMPACT_TRACE(instance, ...) ((void)0)
#endif

static inline compact_state_t* compact_state(bt11p2d_instance_t* instance)
{
    return instance->header.memory;
}

static inline void clear_timeout(bt11p2d_instance_t* instance, size_t slot)
{
    compact_state_t* memory = compact_state(instance);
    instance->header.cold->timeouts[slot] = (compact_times_t){0};
    memory->timeout_active[slot] = false;
}

static inline void clear_cooldown(bt11p2d_instance_t* instance)
{
    compact_state_t* memory = compact_state(instance);
    instance->header.cold->cooldown = (compact_times_t){0};
    memory->cooldown_running = false;
    memory->cooldown_cooling = false;
}

/* Keep the original descriptor-based exit callback and preorder cancellation.
 * Only state access/reset is specific to the new representation. */
static inline void compact_abort_action(bt11p2d_instance_t* instance,
    breeze_node_index_t index, size_t slot, void* user_state)
{
    bool* active = &compact_state(instance)->actions[slot];
    if (!*active) return;
    const breeze_action_desc_t* desc = &instance->header.tree->nodes[index].data.action.desc;
    *active = false;
    if (desc->exit) desc->exit(instance->header.context, desc->parameters, user_state, BREEZE_EXIT_ABORTED);
    COMPACT_TRACE(instance, .kind=BREEZE_TRACE_ACTION_EXIT, .index=index, .reason=BREEZE_EXIT_ABORTED);
}

static inline void compact_abort_node(bt11p2d_instance_t* instance,
    breeze_node_index_t index, bool reset_history)
{
    compact_state_t* memory = compact_state(instance);
    switch (index) {
        case 0: memory->cursors[CURSOR_0] = COMPACT_INVALID_CURSOR; break;
        case 1: memory->cursors[CURSOR_1] = COMPACT_INVALID_CURSOR; break;
        case 5: memory->cursors[CURSOR_5] = COMPACT_INVALID_CURSOR; break;
        case 7: memory->cursors[CURSOR_7] = COMPACT_INVALID_CURSOR; break;
        case 9: memory->cursors[CURSOR_9] = COMPACT_INVALID_CURSOR; break;
        case 14: memory->cursors[CURSOR_14] = COMPACT_INVALID_CURSOR; break;
        case 17: memory->cursors[CURSOR_17] = COMPACT_INVALID_CURSOR; break;
        case 23: memory->cursors[CURSOR_23] = COMPACT_INVALID_CURSOR; break;
        case 4: compact_abort_action(instance, 4, ACTION_4, NULL); break;
        case 11: compact_abort_action(instance, 11, ACTION_11, NULL); break;
        case 12: compact_abort_action(instance, 12, ACTION_12, NULL); break;
        case 13: compact_abort_action(instance, 13, ACTION_13, NULL); break;
        case 15: compact_abort_action(instance, 15, ACTION_15, NULL); break;
        case 16: compact_abort_action(instance, 16, ACTION_16, &WAIT_REGION(instance)->waits[0]); break;
        case 21: compact_abort_action(instance, 21, ACTION_21, NULL); break;
        case 26: compact_abort_action(instance, 26, ACTION_26, NULL); break;
        case 27: compact_abort_action(instance, 27, ACTION_27, NULL); break;
        case 28: compact_abort_action(instance, 28, ACTION_28, NULL); break;
        case 29: compact_abort_action(instance, 29, ACTION_29, &WAIT_REGION(instance)->waits[1]); break;
        case 30: compact_abort_action(instance, 30, ACTION_30, NULL); break;
        case 31: compact_abort_action(instance, 31, ACTION_31, NULL); break;
        case 3: clear_timeout(instance, TIMER_3); break;
        case 19: clear_timeout(instance, TIMER_19); break;
        case 24: clear_timeout(instance, TIMER_24); break;
        case 8:
            if (reset_history || !memory->cooldown_cooling) clear_cooldown(instance);
            break;
        default: break; /* Stateless node, not visited by a valid sparse range. */
    }
}

/* First stateful node whose preorder index is at least root. */
static size_t stateful_lower_bound(const breeze_tree_t* tree, breeze_node_index_t root)
{
    size_t first = 0;
    size_t last = tree->stateful_node_count;
    while (first < last) {
        const size_t middle = first + (last - first) / 2;
        if (tree->stateful_nodes[middle] < root) {
            first = middle + 1;
        } else {
            last = middle;
        }
    }
    return first;
}

static void abort_range(
    bt11p2d_instance_t* instance,
    breeze_node_index_t root,
    bool reset_history
)
{
    const breeze_tree_t* tree = instance->header.tree;
    const breeze_node_t* nodes = tree->nodes;
    if (tree->stateful_node_count == 0) {
        return;
    }
    const breeze_node_index_t end = nodes[root].subtree_end;

    size_t first = 0;
    bool dense = !tree->stateful_nodes;

    if (!dense) {
        first = root == 0 ? 0 : stateful_lower_bound(tree, root);
        const size_t length = (size_t)(end - root);

        /* A strictly increasing index spanning both endpoints in exactly
         * length entries contains every node in the subtree. */
        dense = length <= tree->stateful_node_count - first &&
            tree->stateful_nodes[first] == root &&
            tree->stateful_nodes[first + length - 1] == end - 1;
    }

    if (dense) {
        for (breeze_node_index_t i = root; i < end; ++i) {
            compact_abort_node(instance, i, reset_history);
        }
        return;
    }

    for (size_t i = first; i < tree->stateful_node_count; ++i) {
        const breeze_node_index_t index = tree->stateful_nodes[i];
        if (index >= end) {
            break;
        }
        compact_abort_node(instance, index, reset_history);
    }
}

static void compact_abort_subtree(
    bt11p2d_instance_t* instance,
    breeze_node_index_t root
)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_SUBTREE_ABORT, .index = root);
    abort_range(instance, root, false);
}

static void compact_reset(bt11p2d_instance_t* instance)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_INSTANCE_RESET, .index = BREEZE_TRACE_NO_NODE);
    abort_range(instance, 0, true);
}

static inline breeze_error_t compact_action(
    bt11p2d_instance_t* instance, size_t action_slot, void* user_state,
    size_t index, breeze_action_enter_fn on_enter, breeze_action_tick_fn on_tick,
    breeze_action_exit_fn on_exit, const void* parameters, breeze_status_t* status)
{
    (void)index;
    bool* active = &compact_state(instance)->actions[action_slot];
    if (!*active) {
        *active = true;
        COMPACT_TRACE(instance, .kind=BREEZE_TRACE_ACTION_ENTER, .index=index);
        if (on_enter) on_enter(instance->header.context, parameters, user_state);
    }
    const breeze_status_t result = on_tick(instance->header.context, parameters, user_state);
    if (result == BREEZE_SUCCESS || result == BREEZE_FAILURE) {
        const breeze_exit_reason_t reason = result == BREEZE_SUCCESS ? BREEZE_EXIT_SUCCESS : BREEZE_EXIT_FAILURE;
        *active = false;
        if (on_exit) on_exit(instance->header.context, parameters, user_state, reason);
        COMPACT_TRACE(instance, .kind=BREEZE_TRACE_ACTION_EXIT, .index=index, .reason=reason);
    } else if (result != BREEZE_RUNNING) return BREEZE_ERROR_INVALID_STATUS;
    *status = result;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_0(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_1(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_2(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_3(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_4(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_5(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_6(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_7(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_8(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_9(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_10(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_11(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_12(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_13(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_14(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_15(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_16(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_17(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_18(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_19(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_20(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_21(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_22(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_23(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_24(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_25(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_26(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_27(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_28(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_29(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_30(bt11p2d_instance_t* instance, breeze_status_t* status);
static breeze_error_t d_node_31(bt11p2d_instance_t* instance, breeze_status_t* status);

static breeze_error_t d_impl_31(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_31, NULL, 31, enter, tick, leave, &(const action_t){IDLE}, status);
}

static breeze_error_t d_node_31(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 31);
    const breeze_error_t error = d_impl_31(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 31, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_30(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_30, NULL, 30, enter, tick, leave, &(const action_t){PATROL_DONE}, status);
}

static breeze_error_t d_node_30(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 30);
    const breeze_error_t error = d_impl_30(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 30, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_29(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_29, &WAIT_REGION(instance)->waits[1], 29, ref_enter_wait, ref_random_wait_time, NULL, &pause_config, status);
}

static breeze_error_t d_node_29(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 29);
    const breeze_error_t error = d_impl_29(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 29, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_28(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_28, NULL, 28, NULL, ref_wait_while, NULL, &predicate_blocked, status);
}

static breeze_error_t d_node_28(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 28);
    const breeze_error_t error = d_impl_28(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 28, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_27(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_27, NULL, 27, enter, tick, leave, &(const action_t){MOVE}, status);
}

static breeze_error_t d_node_27(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 27);
    const breeze_error_t error = d_impl_27(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 27, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_26(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_26, NULL, 26, enter, tick, leave, &(const action_t){PATH}, status);
}

static breeze_error_t d_node_26(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 26);
    const breeze_error_t error = d_impl_26(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 26, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_25(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = d_node_26(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_SUCCESS ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t d_node_25(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 25);
    const breeze_error_t error = d_impl_25(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 25, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_24(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    compact_state_t* memory = compact_state(instance);
    compact_times_t* state = &instance->header.cold->timeouts[TIMER_24];
    const double now = clock_seconds(
        instance->header.context, NULL
    );
    if (!isfinite(now) || now < 0.0 || (memory->timeout_active[TIMER_24] && now < state->previous)) {
        const bool active = memory->timeout_active[TIMER_24];
        clear_timeout(instance, TIMER_24);
        if (active) {
            compact_abort_subtree(instance, 25);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (!memory->timeout_active[TIMER_24]) {
        state->started = now;
        state->previous = now;
    }
    if (now - state->started >= 2.0) {
        const bool active = memory->timeout_active[TIMER_24];
        clear_timeout(instance, TIMER_24);
        if (active) {
            compact_abort_subtree(instance, 25);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    memory->timeout_active[TIMER_24] = true;
    state->previous = now;
    const breeze_error_t error = d_node_25(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        clear_timeout(instance, TIMER_24);
    }
    return error;
}

static breeze_error_t d_node_24(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 24);
    const breeze_error_t error = d_impl_24(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 24, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_23(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_23];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case COMPACT_INVALID_CURSOR: break;
        case 24: goto child_24;
        case 27: goto child_27;
        case 28: goto child_28;
        case 29: goto child_29;
        case 30: goto child_30;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_24:
    error = d_node_24(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 24u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_27:
    error = d_node_27(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 27u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_28:
    error = d_node_28(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 28u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_29:
    error = d_node_29(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 29u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_30:
    error = d_node_30(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 30u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_23(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 23);
    const breeze_error_t error = d_impl_23(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 23, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_22(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = d_node_23(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_FAILURE : BREEZE_RUNNING;
    return error;
}

static breeze_error_t d_node_22(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 22);
    const breeze_error_t error = d_impl_22(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 22, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_21(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_21, NULL, 21, enter, tick, leave, &(const action_t){SEARCH}, status);
}

static breeze_error_t d_node_21(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 21);
    const breeze_error_t error = d_impl_21(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 21, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_20(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = d_node_21(instance, &result);
    if (error == BREEZE_ERROR_NONE) *status = result == BREEZE_FAILURE ? BREEZE_SUCCESS : BREEZE_RUNNING;
    return error;
}

static breeze_error_t d_node_20(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 20);
    const breeze_error_t error = d_impl_20(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 20, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_19(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    compact_state_t* memory = compact_state(instance);
    compact_times_t* state = &instance->header.cold->timeouts[TIMER_19];
    const double now = clock_seconds(
        instance->header.context, NULL
    );
    if (!isfinite(now) || now < 0.0 || (memory->timeout_active[TIMER_19] && now < state->previous)) {
        const bool active = memory->timeout_active[TIMER_19];
        clear_timeout(instance, TIMER_19);
        if (active) {
            compact_abort_subtree(instance, 20);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (!memory->timeout_active[TIMER_19]) {
        state->started = now;
        state->previous = now;
    }
    if (now - state->started >= 8.0) {
        const bool active = memory->timeout_active[TIMER_19];
        clear_timeout(instance, TIMER_19);
        if (active) {
            compact_abort_subtree(instance, 20);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    memory->timeout_active[TIMER_19] = true;
    state->previous = now;
    const breeze_error_t error = d_node_20(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        clear_timeout(instance, TIMER_19);
    }
    return error;
}

static breeze_error_t d_node_19(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 19);
    const breeze_error_t error = d_impl_19(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 19, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_18(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    *status = remembered(instance->header.context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_18(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 18);
    const breeze_error_t error = d_impl_18(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 18, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_17(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_17];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = d_node_18(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 18u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 18u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_19(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 19u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 19u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_17(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 17);
    const breeze_error_t error = d_impl_17(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 17, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_16(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_16, &WAIT_REGION(instance)->waits[0], 16, ref_enter_wait, ref_wait_time, NULL, &recovery_config, status);
}

static breeze_error_t d_node_16(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 16);
    const breeze_error_t error = d_impl_16(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 16, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_15(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_15, NULL, 15, enter, tick, leave, &(const action_t){NORMAL}, status);
}

static breeze_error_t d_node_15(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 15);
    const breeze_error_t error = d_impl_15(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 15, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_14(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_14];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case COMPACT_INVALID_CURSOR: break;
        case 15: goto child_15;
        case 16: goto child_16;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_15:
    error = d_node_15(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 15u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_16:
    error = d_node_16(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 16u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_14(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 14);
    const breeze_error_t error = d_impl_14(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 14, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_13(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_13, NULL, 13, enter, tick, leave, &(const action_t){SPECIAL_DONE}, status);
}

static breeze_error_t d_node_13(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 13);
    const breeze_error_t error = d_impl_13(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 13, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_12(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_12, NULL, 12, NULL, ref_wait_until, NULL, &predicate_animation, status);
}

static breeze_error_t d_node_12(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 12);
    const breeze_error_t error = d_impl_12(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 12, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_11(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_11, NULL, 11, enter, tick, leave, &(const action_t){SPECIAL_START}, status);
}

static breeze_error_t d_node_11(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 11);
    const breeze_error_t error = d_impl_11(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 11, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_10(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    *status = ref_random_chance(instance->header.context, &chance_config) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_10(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 10);
    const breeze_error_t error = d_impl_10(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 10, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_9(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_9];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    switch (previous) {
        case COMPACT_INVALID_CURSOR: break;
        case 10: goto child_10;
        case 11: goto child_11;
        case 12: goto child_12;
        case 13: goto child_13;
        default: return BREEZE_ERROR_INVALID_STATUS;
    }
child_10:
    error = d_node_10(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 10u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_11:
    error = d_node_11(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 11u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_12:
    error = d_node_12(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 12u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
child_13:
    error = d_node_13(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        *state = result == BREEZE_RUNNING ? 13u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_9(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 9);
    const breeze_error_t error = d_impl_9(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 9, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_8(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    compact_state_t* memory = compact_state(instance);
    compact_times_t* state = &instance->header.cold->cooldown;
    const double now = clock_seconds(
        instance->header.context, NULL
    );
    if (!isfinite(now) || now < 0.0 ||
        ((memory->cooldown_running || memory->cooldown_cooling) && now < state->previous)) {
        /* Fail closed: a broken clock cannot bypass a completed cooldown. */
        if (memory->cooldown_running) {
            clear_cooldown(instance);
            compact_abort_subtree(instance, 9);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (memory->cooldown_cooling) {
        state->previous = now;
        if (now - state->started < 5.0) {
            *status = BREEZE_FAILURE;
            return BREEZE_ERROR_NONE;
        }
        clear_cooldown(instance);
    }
    const breeze_error_t error = d_node_9(instance, status);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }
    state->previous = now;
    memory->cooldown_running = *status == BREEZE_RUNNING;
    if (*status == BREEZE_SUCCESS && 5.0 > 0.0) {
        state->started = now;
        memory->cooldown_cooling = true;
    } else if (!memory->cooldown_running) {
        clear_cooldown(instance);
    }
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_8(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 8);
    const breeze_error_t error = d_impl_8(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 8, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_7(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_7];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = d_node_8(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 8u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 8u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_14(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 14u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 14u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_7(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 7);
    const breeze_error_t error = d_impl_7(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 7, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_6(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    *status = visible(instance->header.context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_6(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 6);
    const breeze_error_t error = d_impl_6(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 6, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_5(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_5];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = d_node_6(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 6u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 6u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_7(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 7u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 7u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_5(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 5);
    const breeze_error_t error = d_impl_5(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 5, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_4(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    return compact_action(instance, ACTION_4, NULL, 4, enter, tick, leave, &(const action_t){RETREAT}, status);
}

static breeze_error_t d_node_4(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 4);
    const breeze_error_t error = d_impl_4(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 4, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_3(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    compact_state_t* memory = compact_state(instance);
    compact_times_t* state = &instance->header.cold->timeouts[TIMER_3];
    const double now = clock_seconds(
        instance->header.context, NULL
    );
    if (!isfinite(now) || now < 0.0 || (memory->timeout_active[TIMER_3] && now < state->previous)) {
        const bool active = memory->timeout_active[TIMER_3];
        clear_timeout(instance, TIMER_3);
        if (active) {
            compact_abort_subtree(instance, 4);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    if (!memory->timeout_active[TIMER_3]) {
        state->started = now;
        state->previous = now;
    }
    if (now - state->started >= 1.0) {
        const bool active = memory->timeout_active[TIMER_3];
        clear_timeout(instance, TIMER_3);
        if (active) {
            compact_abort_subtree(instance, 4);
        }
        *status = BREEZE_FAILURE;
        return BREEZE_ERROR_NONE;
    }
    memory->timeout_active[TIMER_3] = true;
    state->previous = now;
    const breeze_error_t error = d_node_4(instance, status);
    if (error == BREEZE_ERROR_NONE && *status != BREEZE_RUNNING) {
        clear_timeout(instance, TIMER_3);
    }
    return error;
}

static breeze_error_t d_node_3(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 3);
    const breeze_error_t error = d_impl_3(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 3, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_2(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    *status = critical(instance->header.context, NULL) ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_2(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 2);
    const breeze_error_t error = d_impl_2(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 2, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_1(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_1];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = d_node_2(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 2u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 2u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_3(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_SUCCESS) {
        if (previous != COMPACT_INVALID_CURSOR && 3u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 3u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_SUCCESS;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_1(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 1);
    const breeze_error_t error = d_impl_1(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 1, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

static breeze_error_t d_impl_0(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    uint8_t* state = &compact_state(instance)->cursors[CURSOR_0];
    const breeze_node_index_t previous = *state;
    breeze_status_t result = BREEZE_FAILURE;
    breeze_error_t error;
    error = d_node_1(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 1u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 1u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_5(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 5u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 5u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_17(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 17u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 17u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_22(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 22u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 22u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    error = d_node_31(instance, &result);
    if (error != BREEZE_ERROR_NONE) return error;
    if (result != BREEZE_FAILURE) {
        if (previous != COMPACT_INVALID_CURSOR && 31u < previous) compact_abort_subtree(instance, previous);
        *state = result == BREEZE_RUNNING ? 31u : COMPACT_INVALID_CURSOR;
        *status = result;
        return BREEZE_ERROR_NONE;
    }
    *state = COMPACT_INVALID_CURSOR;
    *status = BREEZE_FAILURE;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t d_node_0(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_ENTER, .index = 0);
    const breeze_error_t error = d_impl_0(instance, status);
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_NODE_RESULT, .index = 0, .error = error, .status = error == BREEZE_ERROR_NONE ? *status : BREEZE_FAILURE);
    return error;
}

breeze_error_t bt11p2d_tick(bt11p2d_instance_t* instance, breeze_status_t* status)
{
    if (!instance || !status) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    if (instance->header.busy) {
        return BREEZE_ERROR_BUSY;
    }

    instance->header.busy = true;
    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_TICK_BEGIN, .index = BREEZE_TRACE_NO_NODE);
    breeze_status_t result = BREEZE_FAILURE;
    const breeze_error_t error = d_node_0(instance, &result);

    if (error == BREEZE_ERROR_NONE) {
        *status = result;
    } else {
        compact_reset(instance);
    }

    COMPACT_TRACE(instance, .kind = BREEZE_TRACE_TICK_END, .index = BREEZE_TRACE_NO_NODE,
        .error = error, .status = error == BREEZE_ERROR_NONE ? result : BREEZE_FAILURE);
    instance->header.busy = false;
    return error;
}


size_t bt11p2d_state_size(void) { return sizeof(compact_state_t)+sizeof(cold_state_t); }
size_t bt11p2d_instance_size(void) { return sizeof(bt11p2d_instance_t); }

bt11p2d_instance_t* bt11p2d_create(const breeze_tree_t* validated_tree, void* context)
{
    if (!validated_tree || !context) return NULL;
    bt11p2d_instance_t* instance = malloc(sizeof(*instance)+sizeof(cold_state_t));
    if (!instance) return NULL;
    instance->header = (compact_header_t){.tree=validated_tree, .context=context, .memory=&instance->state};
    instance->header.cold = (void*)(instance+1);
    *instance->header.cold = (cold_state_t){0};
    instance->state = (compact_state_t){0};
    for (size_t i=0; i<CURSOR_COUNT; ++i) instance->state.cursors[i]=COMPACT_INVALID_CURSOR;
    return instance;
}

breeze_error_t bt11p2d_abort(bt11p2d_instance_t* instance)
{
    if (!instance) return BREEZE_ERROR_INVALID_ARGUMENT;
    if (instance->header.busy) return BREEZE_ERROR_BUSY;
    instance->header.busy=true;
    compact_reset(instance);
    instance->header.busy=false;
    return BREEZE_ERROR_NONE;
}

void bt11p2d_destroy(bt11p2d_instance_t* instance)
{
    if (!instance || instance->header.busy) return;
    (void)bt11p2d_abort(instance);
    free(instance);
}

breeze_error_t bt11p2d_set_trace(bt11p2d_instance_t* instance, bt11p2d_trace_fn sink, void* context)
{
    if (!instance) return BREEZE_ERROR_INVALID_ARGUMENT;
    if (instance->header.busy) return BREEZE_ERROR_BUSY;
#ifdef BREEZE_ENABLE_TRACE
    instance->header.trace_sink=sink;
    instance->header.trace_context=sink ? context : NULL;
#else
    (void)context;
    if (sink) return BREEZE_ERROR_UNSUPPORTED_FEATURE;
#endif
    return BREEZE_ERROR_NONE;
}

/* Compare meaningful fields to the original representation, not padding.
 * The reference's two wait payloads are copied into the identical typed
 * reference layout only while active (enter has initialized them). */
static bool same_wait(const wait_state_t* actual, const unsigned char* reference)
{
    wait_state_t expected;
    memcpy(&expected, reference, sizeof(expected));
    return actual->initialized == expected.initialized &&
        (!actual->initialized || (actual->started == expected.started &&
        actual->previous == expected.previous && actual->duration == expected.duration));
}

bool bt11p2d_matches(const bt11p2d_instance_t* instance, const breeze_instance_t* reference)
{
    if (!instance || !reference || instance->header.busy || reference->busy ||
        instance->header.tree != reference->tree) return false;
    const compact_state_t* memory=instance->header.memory;
    const breeze_node_t* nodes=reference->tree->nodes;
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[0].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_0]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_0];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[1].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_1]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_1];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[5].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_5]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_5];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[7].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_7]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_7];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[9].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_9]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_9];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[14].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_14]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_14];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[17].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_17]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_17];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_composite_state_t* expected=(const void*)(reference->memory+nodes[23].state_offset);
        const uint32_t cursor=memory->cursors[CURSOR_23]==COMPACT_INVALID_CURSOR ? BREEZE_INVALID_NODE_INDEX : memory->cursors[CURSOR_23];
        if (cursor!=expected->running_child) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[4].state_offset);
        if (memory->actions[ACTION_4]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[11].state_offset);
        if (memory->actions[ACTION_11]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[12].state_offset);
        if (memory->actions[ACTION_12]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[13].state_offset);
        if (memory->actions[ACTION_13]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[15].state_offset);
        if (memory->actions[ACTION_15]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[16].state_offset);
        if (memory->actions[ACTION_16]!=expected->active) return false;
        if (expected->active && !same_wait(&WAIT_REGION(instance)->waits[0], reference->memory+nodes[16].data.action.user_state_offset)) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[21].state_offset);
        if (memory->actions[ACTION_21]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[26].state_offset);
        if (memory->actions[ACTION_26]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[27].state_offset);
        if (memory->actions[ACTION_27]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[28].state_offset);
        if (memory->actions[ACTION_28]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[29].state_offset);
        if (memory->actions[ACTION_29]!=expected->active) return false;
        if (expected->active && !same_wait(&WAIT_REGION(instance)->waits[1], reference->memory+nodes[29].data.action.user_state_offset)) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[30].state_offset);
        if (memory->actions[ACTION_30]!=expected->active) return false;
    }
    {
        const breeze_action_state_t* expected=(const void*)(reference->memory+nodes[31].state_offset);
        if (memory->actions[ACTION_31]!=expected->active) return false;
    }
    {
        const breeze_timeout_time_state_t* expected=(const void*)(reference->memory+nodes[3].state_offset);
        if (memory->timeout_active[TIMER_3]!=expected->active ||
            instance->header.cold->timeouts[TIMER_3].started!=expected->started || instance->header.cold->timeouts[TIMER_3].previous!=expected->previous) return false;
    }
    {
        const breeze_timeout_time_state_t* expected=(const void*)(reference->memory+nodes[19].state_offset);
        if (memory->timeout_active[TIMER_19]!=expected->active ||
            instance->header.cold->timeouts[TIMER_19].started!=expected->started || instance->header.cold->timeouts[TIMER_19].previous!=expected->previous) return false;
    }
    {
        const breeze_timeout_time_state_t* expected=(const void*)(reference->memory+nodes[24].state_offset);
        if (memory->timeout_active[TIMER_24]!=expected->active ||
            instance->header.cold->timeouts[TIMER_24].started!=expected->started || instance->header.cold->timeouts[TIMER_24].previous!=expected->previous) return false;
    }
    {
        const breeze_cooldown_time_state_t* expected=(const void*)(reference->memory+nodes[8].state_offset);
        if (memory->cooldown_running!=expected->running || memory->cooldown_cooling!=expected->cooling ||
            instance->header.cold->cooldown.started!=expected->started || instance->header.cold->cooldown.previous!=expected->previous) return false;
    }
    return true;
}
