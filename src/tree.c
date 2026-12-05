// SPDX-License-Identifier: MIT
#include "tree.h"

#include <stdlib.h>
#include <string.h>

static bool is_valid_composite_policy(breeze_composite_policy_t policy)
{
    return policy == BREEZE_COMPOSITE_REACTIVE ||
           policy == BREEZE_COMPOSITE_MEMORY;
}

static bool is_valid_parallel_policy(breeze_parallel_policy_t policy)
{
    return policy == BREEZE_PARALLEL_ALL ||
           policy == BREEZE_PARALLEL_ANY;
}

static bool is_power_of_two(size_t value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

static breeze_error_t validate_action(const breeze_action_desc_t* desc)
{
    if (!desc->tick) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    if (desc->state_size == 0) {
        if (desc->state_alignment != 0) {
            return BREEZE_ERROR_INVALID_ARGUMENT;
        }
        return BREEZE_ERROR_NONE;
    }

    if (!is_power_of_two(desc->state_alignment)) {
        return BREEZE_ERROR_UNSUPPORTED_ALIGNMENT;
    }

    if (desc->state_alignment > _Alignof(max_align_t)) {
        return BREEZE_ERROR_UNSUPPORTED_ALIGNMENT;
    }

    return BREEZE_ERROR_NONE;
}

static breeze_error_t validate_node(
    const breeze_node_t* node,
    breeze_node_index_t index
)
{
    const bool has_children = node->subtree_end > index + 1u;

    switch (node->type) {
        case BREEZE_NODE_ACTION:
            if (has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            return validate_action(&node->data.action.desc);

        case BREEZE_NODE_CONDITION:
            if (has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            if (!node->data.condition.callback) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            if (!is_valid_composite_policy(node->data.composite.policy)) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_PARALLEL:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            if (!is_valid_parallel_policy(node->data.parallel.policy)) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_INVERTER:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            return BREEZE_ERROR_NONE;

        default:
            return BREEZE_ERROR_INVALID_ARGUMENT;
    }
}

static breeze_error_t validate_subtree(
    const breeze_node_t* nodes,
    breeze_node_index_t index,
    breeze_node_index_t parent_end,
    size_t depth
)
{
    if (depth > BREEZE_MAX_TREE_DEPTH) {
        return BREEZE_ERROR_DEPTH_LIMIT;
    }
    if (index >= parent_end) {
        return BREEZE_ERROR_INVALID_STRUCTURE;
    }

    const breeze_node_t* node = &nodes[index];
    if (node->subtree_end <= index || node->subtree_end > parent_end) {
        return BREEZE_ERROR_INVALID_STRUCTURE;
    }

    breeze_error_t error = validate_node(node, index);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }

    size_t child_count = 0;
    breeze_node_index_t child = index + 1u;
    while (child < node->subtree_end) {
        error = validate_subtree(nodes, child, node->subtree_end, depth + 1u);
        if (error != BREEZE_ERROR_NONE) {
            return error;
        }
        ++child_count;
        child = nodes[child].subtree_end;
    }

    if (node->type == BREEZE_NODE_INVERTER && child_count != 1) {
        return BREEZE_ERROR_INVALID_STRUCTURE;
    }
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_tree_validate(const breeze_node_t* nodes, size_t node_count)
{
    if (!nodes) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (node_count == 0) {
        return BREEZE_ERROR_INVALID_STRUCTURE;
    }
    if (node_count >= UINT32_MAX) {
        return BREEZE_ERROR_OVERFLOW;
    }

    const breeze_node_index_t end = (breeze_node_index_t)node_count;
    if (nodes[0].subtree_end != end) {
        return BREEZE_ERROR_INVALID_STRUCTURE;
    }
    return validate_subtree(nodes, 0, end, 1);
}

breeze_error_t breeze_tree_create(
    const breeze_node_t* nodes,
    size_t node_count,
    breeze_tree_t** result
)
{
    if (!result) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    *result = NULL;
    if (node_count > SIZE_MAX / sizeof(breeze_node_t)) {
        return BREEZE_ERROR_OVERFLOW;
    }

    const breeze_error_t error = breeze_tree_validate(nodes, node_count);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }

    breeze_tree_t* tree = malloc(sizeof(*tree));
    if (!tree) {
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }

    const size_t nodes_size = node_count * sizeof(breeze_node_t);
    tree->nodes = malloc(nodes_size);
    if (!tree->nodes) {
        free(tree);
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    memcpy(tree->nodes, nodes, nodes_size);
    tree->node_count = node_count;

    for (size_t i = 0; i < node_count; ++i) {
        breeze_node_t* node = &tree->nodes[i];
        node->state_offset = BREEZE_INVALID_STATE_OFFSET;
        if (node->type == BREEZE_NODE_ACTION) {
            node->data.action.user_state_offset = BREEZE_INVALID_STATE_OFFSET;
        }
    }

    *result = tree;
    return BREEZE_ERROR_NONE;
}

void breeze_tree_destroy(breeze_tree_t* tree)
{
    if (!tree) {
        return;
    }
    free(tree->nodes);
    free(tree);
}

size_t breeze_tree_get_node_count(const breeze_tree_t* tree)
{
    return tree ? tree->node_count : 0;
}
