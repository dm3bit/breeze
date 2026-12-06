// SPDX-License-Identifier: MIT
#include "breeze_inspect.h"
#include "tree.h"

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
