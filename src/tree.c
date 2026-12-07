// SPDX-License-Identifier: MIT
#include "tree.h"
#include "state.h"
#include "allocation.h"

#include <math.h>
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

        case BREEZE_NODE_UTILITY_SELECTOR:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            return is_valid_composite_policy(node->data.utility_selector.desc.policy) &&
                isfinite(node->data.utility_selector.desc.switch_threshold) &&
                node->data.utility_selector.desc.switch_threshold >= 0.0 &&
                (node->data.utility_selector.desc.policy == BREEZE_COMPOSITE_REACTIVE ||
                 node->data.utility_selector.desc.switch_threshold == 0.0)
                ? BREEZE_ERROR_NONE : BREEZE_ERROR_INVALID_ARGUMENT;

        case BREEZE_NODE_WEIGHTED_SELECTOR:
        case BREEZE_NODE_RANDOM_SELECTOR:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            return node->data.random_selector.desc.random ? BREEZE_ERROR_NONE :
                BREEZE_ERROR_INVALID_ARGUMENT;

        case BREEZE_NODE_PARALLEL:
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            if (!is_valid_parallel_policy(node->data.parallel.policy)) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_REPEAT:
        case BREEZE_NODE_RETRY:
            if (node->data.repetition_limit == 0) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            if (!has_children) {
                return BREEZE_ERROR_INVALID_STRUCTURE;
            }
            return BREEZE_ERROR_NONE;

        case BREEZE_NODE_TIMEOUT:
            if (node->data.timeout_ticks == 0) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return has_children ? BREEZE_ERROR_NONE : BREEZE_ERROR_INVALID_STRUCTURE;

        case BREEZE_NODE_TIMEOUT_TIME:
            if (!node->data.timeout_time.clock ||
                !isfinite(node->data.timeout_time.duration) ||
                node->data.timeout_time.duration < 0.0) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return has_children ? BREEZE_ERROR_NONE : BREEZE_ERROR_INVALID_STRUCTURE;

        case BREEZE_NODE_COOLDOWN:
            return has_children ? BREEZE_ERROR_NONE : BREEZE_ERROR_INVALID_STRUCTURE;

        case BREEZE_NODE_COOLDOWN_TIME:
            if (!node->data.cooldown_time.clock ||
                !isfinite(node->data.cooldown_time.duration) ||
                node->data.cooldown_time.duration < 0.0) {
                return BREEZE_ERROR_INVALID_ARGUMENT;
            }
            return has_children ? BREEZE_ERROR_NONE : BREEZE_ERROR_INVALID_STRUCTURE;

        case BREEZE_NODE_REPEAT_FOREVER:
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
        case BREEZE_NODE_SUCCEEDER:
        case BREEZE_NODE_FAILER:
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

    if (breeze_node_is_decorator(node->type) && child_count != 1) {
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

/* Reserve a nonempty aligned region without overflowing size_t or using
 * the invalid-offset sentinel. The input alignment has been validated. */
static bool reserve_state(
    size_t* cursor,
    size_t* max_alignment,
    size_t size,
    size_t alignment,
    size_t* offset
)
{
    const size_t remainder = *cursor % alignment;
    const size_t padding = remainder ? alignment - remainder : 0;

    if (padding > SIZE_MAX - *cursor) {
        return false;
    }

    const size_t start = *cursor + padding;
    if (size >= SIZE_MAX - start) {
        return false;
    }

    *offset = start;
    *cursor = start + size;
    if (alignment > *max_alignment) {
        *max_alignment = alignment;
    }

    return true;
}

/* During packing, each region is reserved exactly once, in its alignment class. */
static bool reserve_state_class(
    size_t pass, size_t* cursor, size_t* max_alignment,
    size_t size, size_t alignment, size_t* offset
)
{
    return (pass && pass != alignment) ||
        reserve_state(cursor, max_alignment, size, alignment, offset);
}

/* Called only after structural and descriptor validation. */
static breeze_error_t calculate_state_layout_order(breeze_tree_t* tree, bool packed)
{
    size_t cursor = 0;
    size_t alignment = 1;
    size_t stateful_count = 0;

    for (size_t i = 0; i < tree->node_count; ++i) {
        tree->nodes[i].state_offset = BREEZE_INVALID_STATE_OFFSET;
        if (tree->nodes[i].type == BREEZE_NODE_ACTION) {
            tree->nodes[i].data.action.user_state_offset = BREEZE_INVALID_STATE_OFFSET;
        }
    }

    /* Stable within each alignment class. Zero selects the original preorder layout. */
    for (size_t pass = packed ? _Alignof(max_align_t) : 0;; pass /= 2) {
        for (size_t i = 0; i < tree->node_count; ++i) {
            breeze_node_t* node = &tree->nodes[i];

            switch (node->type) {
                case BREEZE_NODE_ACTION: {
                    breeze_action_definition_t* action = &node->data.action;

                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_action_state_t),
                            _Alignof(breeze_action_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }

                    if (action->desc.state_size != 0 &&
                        !reserve_state_class(pass, &cursor, &alignment,
                            action->desc.state_size, action->desc.state_alignment,
                            &action->user_state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;
                }

                case BREEZE_NODE_SEQUENCE:
                case BREEZE_NODE_SELECTOR:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_composite_state_t),
                            _Alignof(breeze_composite_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_UTILITY_SELECTOR: {
                    size_t count = 0;
                    for (size_t child = i + 1; child < node->subtree_end;
                         child = tree->nodes[child].subtree_end) {
                        ++count;
                    }
                    node->data.utility_selector.child_count = (uint32_t)count;
                    if (count > (SIZE_MAX - sizeof(breeze_utility_state_t)) /
                            sizeof(breeze_utility_candidate_t)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    const size_t size = sizeof(breeze_utility_state_t) +
                        count * sizeof(breeze_utility_candidate_t);
                    if (!reserve_state_class(pass, &cursor, &alignment, size,
                            _Alignof(breeze_utility_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;
                }

                case BREEZE_NODE_WEIGHTED_SELECTOR:
                case BREEZE_NODE_RANDOM_SELECTOR: {
                    size_t count = 0;
                    for (size_t child = i + 1; child < node->subtree_end;
                         child = tree->nodes[child].subtree_end) {
                        ++count;
                    }
                    node->data.random_selector.child_count = (uint32_t)count;
                    if ((size_t)count > (SIZE_MAX - sizeof(breeze_selection_state_t)) /
                            sizeof(breeze_node_index_t)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    const size_t size = sizeof(breeze_selection_state_t) +
                        (size_t)count * sizeof(breeze_node_index_t);
                    if (!reserve_state_class(pass, &cursor, &alignment, size,
                            _Alignof(breeze_selection_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;
                }

                case BREEZE_NODE_PARALLEL: {
                    uint32_t count = 0;
                    for (size_t child = i + 1; child < node->subtree_end;
                         child = tree->nodes[child].subtree_end) {
                        ++count;
                    }
                    node->data.parallel.child_count = count;

                    const size_t entry_size = sizeof(breeze_parallel_child_state_t);
                    if ((size_t)count > SIZE_MAX / entry_size) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            (size_t)count * entry_size,
                            _Alignof(breeze_parallel_child_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;
                }

                case BREEZE_NODE_REPEAT:
                case BREEZE_NODE_RETRY:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_repetition_state_t),
                            _Alignof(breeze_repetition_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_TIMEOUT:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_timeout_state_t),
                            _Alignof(breeze_timeout_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_TIMEOUT_TIME:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_timeout_time_state_t),
                            _Alignof(breeze_timeout_time_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_COOLDOWN:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_cooldown_state_t),
                            _Alignof(breeze_cooldown_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_COOLDOWN_TIME:
                    if (!reserve_state_class(pass, &cursor, &alignment,
                            sizeof(breeze_cooldown_time_state_t),
                            _Alignof(breeze_cooldown_time_state_t), &node->state_offset)) {
                        return BREEZE_ERROR_OVERFLOW;
                    }
                    break;

                case BREEZE_NODE_REPEAT_FOREVER:
                case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
                case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
                case BREEZE_NODE_SUCCEEDER:
                case BREEZE_NODE_FAILER:
                case BREEZE_NODE_CONDITION:
                case BREEZE_NODE_INVERTER:
                    break;

                default:
                    return BREEZE_ERROR_INVALID_ARGUMENT;
            }
        }
        if (pass <= 1) break;
    }
    for (size_t i = 0; i < tree->node_count; ++i) {
        if (tree->nodes[i].state_offset != BREEZE_INVALID_STATE_OFFSET) ++stateful_count;
    }

    tree->stateful_node_count = stateful_count;
    tree->instance_memory_size = cursor;
    tree->instance_memory_alignment = alignment;
    return BREEZE_ERROR_NONE;
}

static breeze_error_t calculate_state_layout(breeze_tree_t* tree)
{
    /* Preserve the original layout when packing would increase size (custom
     * state sizes need not be multiples of their alignment). */
    const breeze_error_t original = calculate_state_layout_order(tree, false);
    const size_t original_size = original == BREEZE_ERROR_NONE ? tree->instance_memory_size : 0;
    const breeze_error_t packed = calculate_state_layout_order(tree, true);
    if (packed == BREEZE_ERROR_NONE &&
        (original != BREEZE_ERROR_NONE || tree->instance_memory_size < original_size)) {
        return BREEZE_ERROR_NONE;
    }
    return calculate_state_layout_order(tree, false);
}

/* Build the sparse index only after all state offsets have been assigned. */
static breeze_error_t build_stateful_index(breeze_tree_t* tree)
{
    const size_t count = tree->stateful_node_count;
    if (count == 0 || count == tree->node_count) {
        return BREEZE_ERROR_NONE;
    }
    if (count > SIZE_MAX / sizeof(*tree->stateful_nodes)) {
        return BREEZE_ERROR_OVERFLOW;
    }
    tree->stateful_nodes = breeze_allocate(&tree->allocator, count * sizeof(*tree->stateful_nodes));
    if (!tree->stateful_nodes) {
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    size_t next = 0;
    for (size_t i = 0; i < tree->node_count; ++i) {
        if (tree->nodes[i].state_offset != BREEZE_INVALID_STATE_OFFSET) {
            tree->stateful_nodes[next++] = (breeze_node_index_t)i;
        }
    }
    return BREEZE_ERROR_NONE;
}

breeze_error_t breeze_tree_create(
    const breeze_node_t* nodes,
    size_t node_count,
    breeze_tree_t** result
)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    return breeze_tree_create_with_allocator(nodes, node_count, &allocator, result);
}

breeze_error_t breeze_tree_create_with_allocator(
    const breeze_node_t* nodes,
    size_t node_count,
    const breeze_allocator_t* allocator,
    breeze_tree_t** result
)
{
    if (!result) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    *result = NULL;
    if (!breeze_allocator_is_valid(allocator)) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }
    if (node_count > SIZE_MAX / sizeof(breeze_node_t)) {
        return BREEZE_ERROR_OVERFLOW;
    }

    const breeze_error_t error = breeze_tree_validate(nodes, node_count);
    if (error != BREEZE_ERROR_NONE) {
        return error;
    }

    const breeze_allocator_t copy = *allocator;
    breeze_tree_t* tree = breeze_allocate(&copy, sizeof(*tree));
    if (!tree) {
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }

    const size_t nodes_size = node_count * sizeof(breeze_node_t);
    tree->allocator = copy;
    tree->nodes = breeze_allocate(&copy, nodes_size);
    if (!tree->nodes) {
        breeze_deallocate(&copy, tree, sizeof(*tree));
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    memcpy(tree->nodes, nodes, nodes_size);
    tree->node_count = node_count;
    for (size_t i = 0; i < node_count; ++i) {
        breeze_node_t* node = &tree->nodes[i];
        if (node->type == BREEZE_NODE_SEQUENCE || node->type == BREEZE_NODE_SELECTOR) {
            node->data.composite.continue_status = node->type == BREEZE_NODE_SEQUENCE
                ? BREEZE_SUCCESS : BREEZE_FAILURE;
        }
    }
    tree->stateful_nodes = NULL;
    tree->stateful_node_count = 0;
    tree->owned_parameters = NULL;
    tree->owned_parameters_size = 0;
    tree->metadata = NULL;
    tree->weights = NULL;
    tree->utilities = NULL;

    const breeze_error_t layout_error = calculate_state_layout(tree);
    if (layout_error != BREEZE_ERROR_NONE) {
        breeze_tree_destroy(tree);
        return layout_error;
    }

    const breeze_error_t index_error = build_stateful_index(tree);
    if (index_error != BREEZE_ERROR_NONE) {
        breeze_tree_destroy(tree);
        return index_error;
    }

    *result = tree;
    return BREEZE_ERROR_NONE;
}

void breeze_tree_destroy(breeze_tree_t* tree)
{
    if (!tree) {
        return;
    }
    const breeze_allocator_t allocator = tree->allocator;
    if (tree->metadata) {
        breeze_deallocate(&allocator, tree->metadata, tree->metadata->size);
    }
    if (tree->utilities) {
        for (size_t i = 0; i < tree->node_count; ++i) {
            const breeze_utility_entry_t* entry = &tree->utilities[i];
            if (entry->owned_size) {
                breeze_deallocate(&allocator, (void*)entry->parameters, entry->owned_size);
            }
        }
        breeze_deallocate(&allocator, tree->utilities,
            tree->node_count * sizeof(*tree->utilities));
    }
    breeze_deallocate(&allocator, tree->weights, tree->node_count * sizeof(double));
    breeze_deallocate(&allocator, tree->owned_parameters, tree->owned_parameters_size);
    breeze_deallocate(&allocator, tree->stateful_nodes,
        tree->stateful_node_count * sizeof(*tree->stateful_nodes));
    breeze_deallocate(&allocator, tree->nodes, tree->node_count * sizeof(*tree->nodes));
    breeze_deallocate(&allocator, tree, sizeof(*tree));
}

size_t breeze_tree_get_node_count(const breeze_tree_t* tree)
{
    return tree ? tree->node_count : 0;
}

size_t breeze_tree_get_instance_memory_size(const breeze_tree_t* tree)
{
    return tree ? tree->instance_memory_size : 0;
}
