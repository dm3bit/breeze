// SPDX-License-Identifier: MIT
#include "instance.h"

#include <stdlib.h>

static inline void initialize_node(breeze_instance_t* instance, const breeze_node_t* node)
{
    void* state = breeze_instance_state(instance, node->state_offset);

    switch (node->type) {
        case BREEZE_NODE_ACTION:
            *(breeze_action_state_t*)state = (breeze_action_state_t) {
                .active = false,
            };
            break;

        case BREEZE_NODE_SEQUENCE:
        case BREEZE_NODE_SELECTOR:
            *(breeze_composite_state_t*)state = (breeze_composite_state_t) {
                .running_child = BREEZE_INVALID_NODE_INDEX,
            };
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
            *(breeze_repetition_state_t*)state = (breeze_repetition_state_t) {0};
            break;

        case BREEZE_NODE_TIMEOUT:
            *(breeze_timeout_state_t*)state = (breeze_timeout_state_t) {0};
            break;

        case BREEZE_NODE_TIMEOUT_TIME:
            *(breeze_timeout_time_state_t*)state = (breeze_timeout_time_state_t) {0};
            break;

        case BREEZE_NODE_COOLDOWN:
            *(breeze_cooldown_state_t*)state = (breeze_cooldown_state_t) {0};
            break;

        case BREEZE_NODE_COOLDOWN_TIME:
            *(breeze_cooldown_time_state_t*)state = (breeze_cooldown_time_state_t) {0};
            break;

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

static void initialize_state(breeze_instance_t* instance)
{
    const breeze_tree_t* tree = instance->tree;
    if (tree->stateful_nodes) {
        for (size_t i = 0; i < tree->stateful_node_count; ++i) {
            initialize_node(instance, &tree->nodes[tree->stateful_nodes[i]]);
        }
    } else {
        /* Empty index or implicit dense index. */
        for (size_t i = 0; i < tree->stateful_node_count; ++i) {
            initialize_node(instance, &tree->nodes[i]);
        }
    }
}

breeze_instance_t* breeze_instance_create(
    const breeze_tree_t* tree,
    void* context
)
{
    if (!tree) {
        return NULL;
    }

    const size_t alignment = tree->instance_memory_alignment;
    const size_t remainder = sizeof(breeze_instance_t) % alignment;
    const size_t padding = remainder ? alignment - remainder : 0;

    if (padding > SIZE_MAX - sizeof(breeze_instance_t)) {
        return NULL;
    }

    const size_t offset = sizeof(breeze_instance_t) + padding;

    if (tree->instance_memory_size > SIZE_MAX - offset) {
        return NULL;
    }

    /* The trailing storage has no declared array type. Typed initialization
     * establishes the effective types of library-owned state objects. */
    unsigned char* allocation = malloc(offset + tree->instance_memory_size);

    if (!allocation) {
        return NULL;
    }

    breeze_instance_t* instance = (void*)allocation;
    *instance = (breeze_instance_t) {
        .tree = tree,
        .context = context,
        .memory = tree->instance_memory_size ? allocation + offset : NULL,
        .busy = false,
    };

    initialize_state(instance);

    return instance;
}

void breeze_instance_destroy(breeze_instance_t* instance)
{
    if (!instance || instance->busy) {
        return;
    }

    (void)breeze_instance_abort(instance);
    free(instance);
}

const breeze_tree_t* breeze_instance_get_tree(const breeze_instance_t* instance)
{
    return instance ? instance->tree : NULL;
}

void* breeze_instance_get_context(const breeze_instance_t* instance)
{
    return instance ? instance->context : NULL;
}
