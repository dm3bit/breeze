// SPDX-License-Identifier: MIT
#include "breeze_inspect.h"
#include "instance.h"

breeze_error_t breeze_tree_inspect_node(
    const breeze_tree_t* tree,
    size_t index,
    breeze_node_info_t* info
)
{
    if (!tree || !info || index >= tree->node_count) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    const breeze_node_t* node = &tree->nodes[index];
    breeze_node_info_t result = {
        .subtree_end = node->subtree_end,
        .has_state = node->state_offset != BREEZE_INVALID_STATE_OFFSET,
    };

    switch (node->type) {
        case BREEZE_NODE_ACTION:
            result.kind = BREEZE_INSPECT_ACTION;
            result.config.action.state_size = node->data.action.desc.state_size;
            result.config.action.state_alignment = node->data.action.desc.state_alignment;
            break;
        case BREEZE_NODE_CONDITION:
            result.kind = BREEZE_INSPECT_CONDITION;
            break;
        case BREEZE_NODE_SEQUENCE:
            result.kind = BREEZE_INSPECT_SEQUENCE;
            result.config.composite_policy = node->data.composite.policy;
            break;
        case BREEZE_NODE_SELECTOR:
            result.kind = BREEZE_INSPECT_SELECTOR;
            result.config.composite_policy = node->data.composite.policy;
            break;
        case BREEZE_NODE_UTILITY_SELECTOR:
            result.kind = BREEZE_INSPECT_UTILITY_SELECTOR;
            result.config.composite_policy = node->data.utility_selector.desc.policy;
            break;
        case BREEZE_NODE_WEIGHTED_SELECTOR:
        case BREEZE_NODE_RANDOM_SELECTOR:
            result.kind = node->type == BREEZE_NODE_WEIGHTED_SELECTOR
                ? BREEZE_INSPECT_WEIGHTED_SELECTOR : BREEZE_INSPECT_RANDOM_SELECTOR;
            result.config.composite_policy = BREEZE_COMPOSITE_MEMORY;
            break;
        case BREEZE_NODE_PARALLEL:
            result.kind = BREEZE_INSPECT_PARALLEL;
            result.config.parallel_policy = node->data.parallel.policy;
            break;
        case BREEZE_NODE_INVERTER:
            result.kind = BREEZE_INSPECT_INVERTER;
            break;
        case BREEZE_NODE_SUCCEEDER:
            result.kind = BREEZE_INSPECT_SUCCEEDER;
            break;
        case BREEZE_NODE_FAILER:
            result.kind = BREEZE_INSPECT_FAILER;
            break;
        case BREEZE_NODE_REPEAT:
            result.kind = BREEZE_INSPECT_REPEAT;
            result.config.count = node->data.repetition_limit;
            break;
        case BREEZE_NODE_RETRY:
            result.kind = BREEZE_INSPECT_RETRY;
            result.config.count = node->data.repetition_limit;
            break;
        case BREEZE_NODE_TIMEOUT:
            result.kind = BREEZE_INSPECT_TIMEOUT;
            result.config.count = node->data.timeout_ticks;
            break;
        case BREEZE_NODE_TIMEOUT_TIME:
            result.kind = BREEZE_INSPECT_TIMEOUT_TIME;
            result.config.duration = node->data.timeout_time.duration;
            break;
        case BREEZE_NODE_COOLDOWN:
            result.kind = BREEZE_INSPECT_COOLDOWN;
            result.config.count = node->data.cooldown_ticks;
            break;
        case BREEZE_NODE_COOLDOWN_TIME:
            result.kind = BREEZE_INSPECT_COOLDOWN_TIME;
            result.config.duration = node->data.cooldown_time.duration;
            break;
        case BREEZE_NODE_REPEAT_FOREVER:
            result.kind = BREEZE_INSPECT_REPEAT_FOREVER;
            break;
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
            result.kind = BREEZE_INSPECT_REPEAT_UNTIL_FAILURE;
            break;
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
            result.kind = BREEZE_INSPECT_RETRY_UNTIL_SUCCESS;
            break;
        default:
            return BREEZE_ERROR_UNSUPPORTED_NODE;
    }

    if (tree->metadata) {
        size_t first = 0;
        size_t end = tree->metadata->count;
        while (first < end) {
            const size_t middle = first + (end - first) / 2u;
            if (tree->metadata->entries[middle].index < index) {
                first = middle + 1u;
            } else {
                end = middle;
            }
        }
        if (first < tree->metadata->count && tree->metadata->entries[first].index == index) {
            result.name = tree->metadata->entries[first].name;
            result.id = tree->metadata->entries[first].id;
        }
    }
    *info = result;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_instance_inspect_node(
    const breeze_instance_t* instance,
    size_t index,
    breeze_node_state_info_t* info
)
{
    if (!instance || !info || index >= instance->tree->node_count) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }

    const breeze_node_t* node = &instance->tree->nodes[index];
    const void* state = node->state_offset == BREEZE_INVALID_STATE_OFFSET
        ? NULL : instance->memory + node->state_offset;
    breeze_node_state_info_t result = {0};

    switch (node->type) {
        case BREEZE_NODE_ACTION:
            result.kind = BREEZE_INSPECT_STATE_ACTION;
            result.state.action_active = ((const breeze_action_state_t*)state)->active;
            break;
        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR: {
            result.kind = BREEZE_INSPECT_STATE_COMPOSITE;
            const breeze_node_index_t child = ((const breeze_composite_state_t*)state)->running_child;
            result.state.running_child = child == BREEZE_INVALID_NODE_INDEX ? SIZE_MAX : child;
            break;
        }
        case BREEZE_NODE_UTILITY_SELECTOR: {
            result.kind = BREEZE_INSPECT_STATE_COMPOSITE;
            const breeze_node_index_t child = ((const breeze_utility_state_t*)state)->running_child;
            result.state.running_child = child == BREEZE_INVALID_NODE_INDEX ? SIZE_MAX : child;
            break;
        }
        case BREEZE_NODE_WEIGHTED_SELECTOR:
        case BREEZE_NODE_RANDOM_SELECTOR: {
            result.kind = BREEZE_INSPECT_STATE_COMPOSITE;
            const breeze_node_index_t child = ((const breeze_selection_state_t*)state)->running_child;
            result.state.running_child = child == BREEZE_INVALID_NODE_INDEX ? SIZE_MAX : child;
            break;
        }
        case BREEZE_NODE_PARALLEL:
            result.kind = BREEZE_INSPECT_STATE_PARALLEL;
            result.state.parallel_child_count = node->data.parallel.child_count;
            break;
        case BREEZE_NODE_REPEAT:
        case BREEZE_NODE_RETRY:
            result.kind = BREEZE_INSPECT_STATE_REPETITION;
            result.state.completed = ((const breeze_repetition_state_t*)state)->completed;
            break;
        case BREEZE_NODE_TIMEOUT:
            result.kind = BREEZE_INSPECT_STATE_TIMEOUT;
            result.state.evaluated = ((const breeze_timeout_state_t*)state)->evaluated;
            break;
        case BREEZE_NODE_TIMEOUT_TIME: {
            const breeze_timeout_time_state_t* time = state;
            result.kind = BREEZE_INSPECT_STATE_TIMEOUT_TIME;
            result.state.timeout_time.active = time->active;
            result.state.timeout_time.started = time->started;
            result.state.timeout_time.previous = time->previous;
            break;
        }
        case BREEZE_NODE_COOLDOWN:
            result.kind = BREEZE_INSPECT_STATE_COOLDOWN;
            result.state.remaining = ((const breeze_cooldown_state_t*)state)->remaining;
            break;
        case BREEZE_NODE_COOLDOWN_TIME: {
            const breeze_cooldown_time_state_t* time = state;
            result.kind = BREEZE_INSPECT_STATE_COOLDOWN_TIME;
            result.state.cooldown_time.running = time->running;
            result.state.cooldown_time.cooling = time->cooling;
            result.state.cooldown_time.started = time->started;
            result.state.cooldown_time.previous = time->previous;
            break;
        }
        case BREEZE_NODE_CONDITION:
        case BREEZE_NODE_INVERTER:
        case BREEZE_NODE_SUCCEEDER:
        case BREEZE_NODE_FAILER:
        case BREEZE_NODE_REPEAT_FOREVER:
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
            result.kind = BREEZE_INSPECT_STATE_NONE;
            break;
        default:
            return BREEZE_ERROR_UNSUPPORTED_NODE;
    }

    *info = result;
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_instance_inspect_parallel_child(
    const breeze_instance_t* instance,
    size_t index,
    size_t ordinal,
    breeze_inspect_child_state_t* state
)
{
    if (!instance || !state || index >= instance->tree->node_count) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }
    const breeze_node_t* node = &instance->tree->nodes[index];
    if (node->type != BREEZE_NODE_PARALLEL || ordinal >= node->data.parallel.child_count) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    const breeze_parallel_child_state_t* children =
        (const void*)(instance->memory + node->state_offset);
    switch (children[ordinal]) {
        case BREEZE_PARALLEL_CHILD_PENDING:
            *state = BREEZE_INSPECT_CHILD_PENDING;
            break;
        case BREEZE_PARALLEL_CHILD_RUNNING:
            *state = BREEZE_INSPECT_CHILD_RUNNING;
            break;
        case BREEZE_PARALLEL_CHILD_SUCCESS:
            *state = BREEZE_INSPECT_CHILD_SUCCESS;
            break;
        case BREEZE_PARALLEL_CHILD_FAILURE:
            *state = BREEZE_INSPECT_CHILD_FAILURE;
            break;
        default:
            return BREEZE_ERROR_INVALID_STATUS;
    }
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_tree_inspect_child_weight(
    const breeze_tree_t* tree, size_t index, size_t ordinal, double* weight
)
{
    if (!tree || !weight || index >= tree->node_count ||
        tree->nodes[index].type != BREEZE_NODE_WEIGHTED_SELECTOR) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    const breeze_node_t* node = &tree->nodes[index];
    if (ordinal >= node->data.random_selector.child_count) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    size_t child = index + 1;
    while (ordinal--) {
        child = tree->nodes[child].subtree_end;
    }
    *weight = tree->weights ? tree->weights[child] : 1.0;
    return BREEZE_ERROR_NONE;
}
