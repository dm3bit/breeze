// SPDX-License-Identifier: MIT
#include "runtime.h"
#include "action.h"

static inline void abort_node(
    breeze_instance_t* instance, const breeze_node_t* node, bool reset_history
)
{
    void* state = breeze_instance_state(instance, node->state_offset);

    switch (node->type) {
        case BREEZE_NODE_ACTION:
            if (((breeze_action_state_t*)state)->active) {
                finish_action(instance, node, BREEZE_EXIT_ABORTED);
            }
            break;

        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR:
            ((breeze_composite_state_t*)state)->running_child =
                BREEZE_INVALID_NODE_INDEX;
            break;

        case BREEZE_NODE_UTILITY_SELECTOR:
            breeze_utility_clear(state);
            break;

        case BREEZE_NODE_WEIGHTED_SELECTOR:
        case BREEZE_NODE_RANDOM_SELECTOR:
            breeze_selection_clear(state);
            break;

        case BREEZE_NODE_PARALLEL: {
            breeze_parallel_child_state_t* children = state;

            for (size_t j = 0; j < node->data.parallel.child_count; ++j) {
                children[j] = BREEZE_PARALLEL_CHILD_PENDING;
            }
            break;
        }

        case BREEZE_NODE_REPEAT:
        case BREEZE_NODE_RETRY:
            ((breeze_repetition_state_t*)state)->completed = 0;
            break;

        case BREEZE_NODE_TIMEOUT:
            *(breeze_timeout_state_t*)state = (breeze_timeout_state_t) {0};
            break;

        case BREEZE_NODE_TIMEOUT_TIME:
            *(breeze_timeout_time_state_t*)state = (breeze_timeout_time_state_t) {0};
            break;

        case BREEZE_NODE_COOLDOWN:
            if (reset_history) {
                *(breeze_cooldown_state_t*)state = (breeze_cooldown_state_t) {0};
            }
            break;

        case BREEZE_NODE_COOLDOWN_TIME: {
            breeze_cooldown_time_state_t* cooldown = state;
            if (reset_history || !cooldown->cooling) {
                *cooldown = (breeze_cooldown_time_state_t) {0};
            }
            break;
        }

        case BREEZE_NODE_REPEAT_FOREVER:
        case BREEZE_NODE_REPEAT_UNTIL_FAILURE:
        case BREEZE_NODE_RETRY_UNTIL_SUCCESS:
        case BREEZE_NODE_SUCCEEDER:
        case BREEZE_NODE_FAILER:
        case BREEZE_NODE_CONDITION:
        case BREEZE_NODE_INVERTER:
            break;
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
    breeze_instance_t* instance,
    breeze_node_index_t root,
    bool reset_history
)
{
    const breeze_tree_t* tree = instance->tree;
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
            abort_node(instance, &nodes[i], reset_history);
        }
        return;
    }

    for (size_t i = first; i < tree->stateful_node_count; ++i) {
        const breeze_node_index_t index = tree->stateful_nodes[i];
        if (index >= end) {
            break;
        }
        abort_node(instance, &nodes[index], reset_history);
    }
}

void breeze_runtime_abort_subtree(
    breeze_instance_t* instance,
    breeze_node_index_t root
)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_SUBTREE_ABORT, .index = root);
    abort_range(instance, root, false);
}

void breeze_runtime_reset(breeze_instance_t* instance)
{
    BREEZE_TRACE(instance, .kind = BREEZE_TRACE_INSTANCE_RESET, .index = BREEZE_TRACE_NO_NODE);
    abort_range(instance, 0, true);
}

breeze_error_t breeze_instance_abort(breeze_instance_t* instance)
{
    if (!instance) {
        return BREEZE_ERROR_INVALID_ARGUMENT;
    }

    if (instance->busy) {
        return BREEZE_ERROR_BUSY;
    }

    instance->busy = true;
    breeze_runtime_reset(instance);
    instance->busy = false;
    return BREEZE_ERROR_NONE;
}
