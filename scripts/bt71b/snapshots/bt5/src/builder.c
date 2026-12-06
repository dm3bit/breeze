// SPDX-License-Identifier: MIT
#include "tree.h"

#include <stdlib.h>

/* Open composites occupy a bounded construction stack. */
typedef struct {
    breeze_node_index_t index;
    size_t child_count;
} builder_frame_t;

struct breeze_builder {
    breeze_node_t* nodes;
    size_t count;
    size_t capacity;
    builder_frame_t frames[BREEZE_MAX_TREE_DEPTH];
    size_t depth;
    breeze_error_t error;
};

static bool fail(breeze_builder_t* builder, breeze_error_t error)
{
    if (builder && builder->error == BREEZE_ERROR_NONE) {
        builder->error = error;
    }

    return false;
}

static bool ready(const breeze_builder_t* builder)
{
    return builder && builder->error == BREEZE_ERROR_NONE;
}

static bool reserve_node(breeze_builder_t* builder)
{
    size_t limit = SIZE_MAX / sizeof(breeze_node_t);

    if (limit >= UINT32_MAX) {
        limit = UINT32_MAX - 1u;
    }

    if (builder->count >= limit) {
        return fail(builder, BREEZE_ERROR_OVERFLOW);
    }

    if (builder->count < builder->capacity) {
        return true;
    }

    size_t capacity = builder->capacity;

    if (capacity == 0) {
        capacity = limit < 16u ? limit : 16u;
    } else if (capacity > limit / 2u) {
        capacity = limit;
    } else {
        capacity *= 2u;
    }

    breeze_node_t* nodes = realloc(builder->nodes, capacity * sizeof(*nodes));

    if (!nodes) {
        return fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
    }

    builder->nodes = nodes;
    builder->capacity = capacity;
    return true;
}

static bool append(breeze_builder_t* builder, breeze_node_t node, bool open)
{
    if (!ready(builder)) {
        return false;
    }

    if (builder->depth >= BREEZE_MAX_TREE_DEPTH) {
        return fail(builder, BREEZE_ERROR_DEPTH_LIMIT);
    }

    if (builder->depth == 0 && builder->count != 0) {
        return fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    if (builder->depth != 0) {
        const builder_frame_t* parent = &builder->frames[builder->depth - 1u];

        if (breeze_node_is_decorator(builder->nodes[parent->index].type) &&
            parent->child_count != 0) {
            return fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
        }
    }

    if (!reserve_node(builder)) {
        return false;
    }

    const breeze_node_index_t index = (breeze_node_index_t)builder->count;
    node.subtree_end = open ? BREEZE_INVALID_NODE_INDEX : index + 1u;
    node.state_offset = BREEZE_INVALID_STATE_OFFSET;
    builder->nodes[builder->count++] = node;

    if (builder->depth != 0) {
        ++builder->frames[builder->depth - 1u].child_count;
    }

    if (open) {
        builder->frames[builder->depth++] = (builder_frame_t) {
            .index = index,
            .child_count = 0,
        };
    }

    return true;
}

breeze_builder_t* breeze_builder_create(void)
{
    breeze_builder_t* builder = malloc(sizeof(*builder));

    if (builder) {
        *builder = (breeze_builder_t) {0};
    }

    return builder;
}

void breeze_builder_destroy(breeze_builder_t* builder)
{
    if (builder) {
        free(builder->nodes);
        free(builder);
    }
}

void breeze_builder_reset(breeze_builder_t* builder)
{
    if (builder) {
        builder->count = 0;
        builder->depth = 0;
        builder->error = BREEZE_ERROR_NONE;
    }
}

breeze_error_t breeze_builder_get_error(const breeze_builder_t* builder)
{
    return builder ? builder->error : BREEZE_ERROR_INVALID_ARGUMENT;
}

/* Reuse the tree validator for leaf configuration instead of duplicating it. */
static bool append_leaf(breeze_builder_t* builder, breeze_node_t node)
{
    if (!ready(builder)) {
        return false;
    }

    node.subtree_end = 1;
    const breeze_error_t error = breeze_tree_validate(&node, 1);

    if (error != BREEZE_ERROR_NONE) {
        return fail(builder, error);
    }

    return append(builder, node, false);
}

bool breeze_builder_action(breeze_builder_t* builder, const breeze_action_desc_t* desc)
{
    if (!ready(builder)) {
        return false;
    }

    if (!desc) {
        return fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }

    return append_leaf(builder, (breeze_node_t) {
        .type = BREEZE_NODE_ACTION,
        .data.action.desc = *desc,
        .data.action.user_state_offset = BREEZE_INVALID_STATE_OFFSET,
    });
}

bool breeze_builder_condition(breeze_builder_t* builder, breeze_condition_fn callback, const void* parameters)
{
    return append_leaf(builder, (breeze_node_t) {
        .type = BREEZE_NODE_CONDITION,
        .data.condition = { .callback = callback, .parameters = parameters },
    });
}

static bool composite(breeze_builder_t* builder, breeze_node_type_t type, breeze_composite_policy_t policy)
{
    if (policy != BREEZE_COMPOSITE_REACTIVE && policy != BREEZE_COMPOSITE_MEMORY) {
        return fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }

    return append(builder, (breeze_node_t) {
        .type = type,
        .data.composite.policy = policy,
    }, true);
}

bool breeze_builder_sequence(breeze_builder_t* builder, breeze_composite_policy_t policy)
{
    return composite(builder, BREEZE_NODE_SEQUENCE, policy);
}

bool breeze_builder_selector(breeze_builder_t* builder, breeze_composite_policy_t policy)
{
    return composite(builder, BREEZE_NODE_SELECTOR, policy);
}

bool breeze_builder_parallel(breeze_builder_t* builder, breeze_parallel_policy_t policy)
{
    if (policy != BREEZE_PARALLEL_ALL && policy != BREEZE_PARALLEL_ANY) {
        return fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }

    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_PARALLEL,
        .data.parallel.policy = policy,
    }, true);
}

bool breeze_builder_inverter(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_INVERTER }, true);
}

bool breeze_builder_succeeder(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_SUCCEEDER }, true);
}

bool breeze_builder_failer(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_FAILER }, true);
}

static bool repetition(breeze_builder_t* builder, breeze_node_type_t type, size_t limit)
{
    if (limit == 0) {
        return fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }

    return append(builder, (breeze_node_t) {
        .type = type,
        .data.repetition_limit = limit,
    }, true);
}

bool breeze_builder_repeat(breeze_builder_t* builder, size_t count)
{
    return repetition(builder, BREEZE_NODE_REPEAT, count);
}

bool breeze_builder_retry(breeze_builder_t* builder, size_t attempts)
{
    return repetition(builder, BREEZE_NODE_RETRY, attempts);
}

bool breeze_builder_end(breeze_builder_t* builder)
{
    if (!ready(builder)) {
        return false;
    }

    if (builder->depth == 0) {
        return fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    const builder_frame_t* frame = &builder->frames[builder->depth - 1u];

    if (frame->child_count == 0) {
        return fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    builder->nodes[frame->index].subtree_end = (breeze_node_index_t)builder->count;
    --builder->depth;
    return true;
}

breeze_tree_t* breeze_builder_build(breeze_builder_t* builder)
{
    if (!ready(builder)) {
        return NULL;
    }

    if (builder->depth != 0 || builder->count == 0) {
        fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
        return NULL;
    }

    breeze_tree_t* tree = NULL;
    const breeze_error_t error = breeze_tree_create(builder->nodes, builder->count, &tree);

    if (error != BREEZE_ERROR_NONE) {
        fail(builder, error);
        return NULL;
    }

    return tree;
}
