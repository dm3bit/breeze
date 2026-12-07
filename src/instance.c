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

enum {
    INSTANCE_DEFAULT,
    INSTANCE_CUSTOM,
    INSTANCE_EXTERNAL,
};

/* The prefix has fundamental alignment and a size that is a multiple of it. */
typedef union {
    breeze_allocator_t allocator;
    max_align_t alignment;
} instance_prefix_t;

static inline size_t storage_offset(const breeze_tree_t* tree)
{
    const size_t alignment = tree->instance_memory_alignment;
    const size_t remainder = sizeof(breeze_instance_t) % alignment;
    return sizeof(breeze_instance_t) + (remainder ? alignment - remainder : 0);
}

size_t breeze_instance_get_storage_size(const breeze_tree_t* tree)
{
    if (!tree) {
        return 0;
    }
    const size_t offset = storage_offset(tree);
    return tree->instance_memory_size > SIZE_MAX - offset
        ? 0 : offset + tree->instance_memory_size;
}

size_t breeze_instance_get_storage_alignment(const breeze_tree_t* tree)
{
    if (!tree) {
        return 0;
    }
    const size_t alignment = tree->instance_memory_alignment;
    return alignment > _Alignof(breeze_instance_t)
        ? alignment : _Alignof(breeze_instance_t);
}

size_t breeze_instance_get_storage_stride(const breeze_tree_t* tree)
{
    const size_t size = breeze_instance_get_storage_size(tree);
    if (!size) {
        return 0;
    }
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    const size_t remainder = size % alignment;
    const size_t padding = remainder ? alignment - remainder : 0;
    return size > SIZE_MAX - padding ? 0 : size + padding;
}

static inline breeze_instance_t* initialize_instance(
    const breeze_tree_t* tree,
    void* context,
    void* storage,
    unsigned char ownership
)
{
    unsigned char* allocation = storage;
    breeze_instance_t* instance = storage;
    *instance = (breeze_instance_t) {
        .tree = tree,
        .context = context,
        .memory = tree->instance_memory_size ? allocation + storage_offset(tree) : NULL,
        .busy = false,
        .ownership = ownership,
    };
    initialize_state(instance);
    return instance;
}

breeze_instance_t* breeze_instance_create(const breeze_tree_t* tree, void* context)
{
    const size_t size = breeze_instance_get_storage_size(tree);
    if (!size) {
        return NULL;
    }
    void* storage = malloc(size);
    return storage ? initialize_instance(tree, context, storage, INSTANCE_DEFAULT) : NULL;
}

breeze_instance_t* breeze_instance_create_with_allocator(
    const breeze_tree_t* tree,
    void* context,
    const breeze_allocator_t* allocator
)
{
    const size_t size = breeze_instance_get_storage_size(tree);
    if (!size || size > SIZE_MAX - sizeof(instance_prefix_t) ||
        !breeze_allocator_is_valid(allocator)) {
        return NULL;
    }
    const breeze_allocator_t copy = *allocator;
    instance_prefix_t* prefix = copy.allocate(copy.context, sizeof(*prefix) + size);
    if (!prefix) {
        return NULL;
    }
    prefix->allocator = copy;
    return initialize_instance(tree, context, prefix + 1, INSTANCE_CUSTOM);
}

breeze_instance_t* breeze_instance_init(
    const breeze_tree_t* tree,
    void* context,
    void* storage,
    size_t storage_size
)
{
    const size_t size = breeze_instance_get_storage_size(tree);
    if (!size || !storage || storage_size < size ||
        (uintptr_t)storage % breeze_instance_get_storage_alignment(tree) != 0) {
        return NULL;
    }
    return initialize_instance(tree, context, storage, INSTANCE_EXTERNAL);
}

void breeze_instance_destroy(breeze_instance_t* instance)
{
    if (!instance || instance->busy) {
        return;
    }

    (void)breeze_instance_abort(instance);
    if (instance->ownership == INSTANCE_CUSTOM) {
        instance_prefix_t* prefix = (void*)((unsigned char*)instance - sizeof(instance_prefix_t));
        const breeze_allocator_t allocator = prefix->allocator;
        const size_t size = sizeof(*prefix) + breeze_instance_get_storage_size(instance->tree);
        allocator.deallocate(allocator.context, prefix, size);
    } else if (instance->ownership == INSTANCE_DEFAULT) {
        free(instance);
    }
}

const breeze_tree_t* breeze_instance_get_tree(const breeze_instance_t* instance)
{
    return instance ? instance->tree : NULL;
}

void* breeze_instance_get_context(const breeze_instance_t* instance)
{
    return instance ? instance->context : NULL;
}
