// SPDX-License-Identifier: MIT
#include "tree.h"
#include "builder.h"
#include "allocation.h"
#include "breeze_inspect.h"

#include <math.h>
#include <string.h>

/* Open composites occupy a bounded construction stack. */
typedef struct {
    breeze_node_index_t index;
    size_t child_count;
} builder_frame_t;

typedef struct owned_parameter {
    struct owned_parameter* next;
    size_t index;
    size_t offset;
    size_t size;
    void* data;
} owned_parameter_t;

struct breeze_builder {
    breeze_node_metadata_t* metadata;
    size_t metadata_count;
    size_t metadata_capacity;
    owned_parameter_t* owned;
    size_t owned_size;
    breeze_node_t* nodes;
    size_t count;
    size_t capacity;
    double* weights;
    size_t weight_capacity;
    breeze_utility_entry_t* utilities;
    size_t utility_capacity;
    builder_frame_t frames[BREEZE_MAX_TREE_DEPTH];
    size_t depth;
    breeze_error_t error;
    breeze_allocator_t allocator;
};

bool breeze_builder_fail(breeze_builder_t* builder, breeze_error_t error)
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
        return breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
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

    breeze_node_t* nodes = breeze_resize(
        &builder->allocator, builder->nodes,
        builder->capacity * sizeof(*nodes), capacity * sizeof(*nodes)
    );

    if (!nodes) {
        return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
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
        return breeze_builder_fail(builder, BREEZE_ERROR_DEPTH_LIMIT);
    }

    if (builder->depth == 0 && builder->count != 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    if (builder->depth != 0) {
        const builder_frame_t* parent = &builder->frames[builder->depth - 1u];

        if (breeze_node_is_decorator(builder->nodes[parent->index].type) &&
            parent->child_count != 0) {
            return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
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
    const breeze_allocator_t allocator = breeze_allocator_default();
    return breeze_builder_create_with_allocator(&allocator);
}

breeze_builder_t* breeze_builder_create_with_allocator(const breeze_allocator_t* allocator)
{
    if (!breeze_allocator_is_valid(allocator)) {
        return NULL;
    }
    const breeze_allocator_t copy = *allocator;
    breeze_builder_t* builder = breeze_allocate(&copy, sizeof(*builder));

    if (builder) {
        *builder = (breeze_builder_t) {.allocator = copy};
    }

    return builder;
}

static void clear_owned(breeze_builder_t* builder)
{
    while (builder->owned) {
        owned_parameter_t* entry = builder->owned;
        builder->owned = entry->next;
        breeze_deallocate(&builder->allocator, entry->data, entry->size);
        breeze_deallocate(&builder->allocator, entry, sizeof(*entry));
    }
    builder->owned_size = 0;
}

static void clear_metadata(breeze_builder_t* builder)
{
    for (size_t i = 0; i < builder->metadata_count; ++i) {
        const char* name = builder->metadata[i].name;
        if (name) {
            breeze_deallocate(&builder->allocator, (void*)name, strlen(name) + 1u);
        }
    }
    builder->metadata_count = 0;
}

/* Only the most recently appended node can be annotated. Entries remain
 * sorted by preorder index, including when names or IDs are replaced. */
static breeze_node_metadata_t* metadata_entry(breeze_builder_t* builder)
{
    if (builder->metadata_count != 0) {
        breeze_node_metadata_t* last = &builder->metadata[builder->metadata_count - 1u];
        if (last->index == builder->count - 1u) {
            return last;
        }
    }
    if (builder->metadata_count == builder->metadata_capacity) {
        const size_t limit = SIZE_MAX / sizeof(*builder->metadata);
        size_t capacity = builder->metadata_capacity;
        if (capacity == limit) {
            breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
            return NULL;
        }
        capacity = capacity == 0 ? (limit < 16u ? limit : 16u) :
            (capacity > limit / 2u ? limit : capacity * 2u);
        breeze_node_metadata_t* entries = breeze_resize(
            &builder->allocator, builder->metadata,
            builder->metadata_capacity * sizeof(*entries), capacity * sizeof(*entries)
        );
        if (!entries) {
            breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
            return NULL;
        }
        builder->metadata = entries;
        builder->metadata_capacity = capacity;
    }
    breeze_node_metadata_t* entry = &builder->metadata[builder->metadata_count++];
    *entry = (breeze_node_metadata_t){.index = builder->count - 1u};
    return entry;
}

static bool metadata_ready(breeze_builder_t* builder)
{
    if (!ready(builder)) {
        return false;
    }
    if (builder->count == 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }
    return true;
}

bool breeze_builder_set_node_name(breeze_builder_t* builder, const char* name)
{
    if (!metadata_ready(builder)) {
        return false;
    }
    if (!name && (builder->metadata_count == 0 ||
        builder->metadata[builder->metadata_count - 1u].index != builder->count - 1u)) {
        return true;
    }
    breeze_node_metadata_t* entry = metadata_entry(builder);
    if (!entry) {
        return false;
    }
    char* copy = NULL;
    if (name) {
        const size_t length = strlen(name);
        if (length == SIZE_MAX) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
        }
        copy = breeze_allocate(&builder->allocator, length + 1u);
        if (!copy) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
        }
        memcpy(copy, name, length + 1u);
    }
    if (entry->name) {
        breeze_deallocate(&builder->allocator, (void*)entry->name, strlen(entry->name) + 1u);
    }
    entry->name = copy;
    return true;
}

bool breeze_builder_set_node_id(breeze_builder_t* builder, uint64_t id)
{
    if (!metadata_ready(builder)) {
        return false;
    }
    if (id == 0 && (builder->metadata_count == 0 ||
        builder->metadata[builder->metadata_count - 1u].index != builder->count - 1u)) {
        return true;
    }
    breeze_node_metadata_t* entry = metadata_entry(builder);
    if (!entry) {
        return false;
    }
    entry->id = id;
    return true;
}

static breeze_error_t copy_metadata_to_tree(const breeze_builder_t* builder, breeze_tree_t* tree)
{
    size_t count = 0;
    size_t names_size = 0;
    for (size_t i = 0; i < builder->metadata_count; ++i) {
        const breeze_node_metadata_t* entry = &builder->metadata[i];
        if (!entry->name && entry->id == 0) {
            continue;
        }
        ++count;
        if (entry->name) {
            const size_t length = strlen(entry->name);
            if (length >= SIZE_MAX - names_size) {
                return BREEZE_ERROR_OVERFLOW;
            }
            names_size += length + 1u;
        }
    }
    if (count == 0) {
        return BREEZE_ERROR_NONE;
    }
    if (count > (SIZE_MAX - sizeof(breeze_tree_metadata_t)) / sizeof(breeze_node_metadata_t)) {
        return BREEZE_ERROR_OVERFLOW;
    }
    const size_t base = sizeof(breeze_tree_metadata_t) + count * sizeof(breeze_node_metadata_t);
    if (names_size > SIZE_MAX - base) {
        return BREEZE_ERROR_OVERFLOW;
    }
    breeze_tree_metadata_t* metadata = breeze_allocate(&tree->allocator, base + names_size);
    if (!metadata) {
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    metadata->count = count;
    metadata->size = base + names_size;
    char* names = (char*)metadata + base;
    size_t next = 0;
    for (size_t i = 0; i < builder->metadata_count; ++i) {
        const breeze_node_metadata_t* entry = &builder->metadata[i];
        if (!entry->name && entry->id == 0) {
            continue;
        }
        metadata->entries[next] = *entry;
        if (entry->name) {
            const size_t size = strlen(entry->name) + 1u;
            memcpy(names, entry->name, size);
            metadata->entries[next].name = names;
            names += size;
        }
        ++next;
    }
    tree->metadata = metadata;
    return BREEZE_ERROR_NONE;
}

static void clear_utilities(breeze_builder_t* builder)
{
    for (size_t i = 0; i < builder->utility_capacity; ++i) {
        const breeze_utility_entry_t* entry = &builder->utilities[i];
        if (entry->owned_size) {
            breeze_deallocate(&builder->allocator, (void*)entry->parameters, entry->owned_size);
        }
    }
    breeze_deallocate(&builder->allocator, builder->utilities,
        builder->utility_capacity * sizeof(*builder->utilities));
    builder->utilities = NULL;
    builder->utility_capacity = 0;
}

void breeze_builder_destroy(breeze_builder_t* builder)
{
    if (builder) {
        clear_owned(builder);
        clear_metadata(builder);
        clear_utilities(builder);
        const breeze_allocator_t allocator = builder->allocator;
        breeze_deallocate(&allocator, builder->metadata,
            builder->metadata_capacity * sizeof(*builder->metadata));
        breeze_deallocate(&allocator, builder->weights, builder->weight_capacity * sizeof(double));
        breeze_deallocate(&allocator, builder->nodes,
            builder->capacity * sizeof(*builder->nodes));
        breeze_deallocate(&allocator, builder, sizeof(*builder));
    }
}

void breeze_builder_reset(breeze_builder_t* builder)
{
    if (builder) {
        clear_owned(builder);
        clear_metadata(builder);
        clear_utilities(builder);
        breeze_deallocate(&builder->allocator, builder->weights,
            builder->weight_capacity * sizeof(double));
        builder->weights = NULL;
        builder->weight_capacity = 0;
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
static bool validate_leaf(breeze_builder_t* builder, breeze_node_t node)
{
    if (!ready(builder)) {
        return false;
    }

    node.subtree_end = 1;
    const breeze_error_t error = breeze_tree_validate(&node, 1);

    if (error != BREEZE_ERROR_NONE) {
        return breeze_builder_fail(builder, error);
    }

    return true;
}

static bool append_leaf(breeze_builder_t* builder, breeze_node_t node)
{
    return validate_leaf(builder, node) && append(builder, node, false);
}

bool breeze_builder_action(breeze_builder_t* builder, const breeze_action_desc_t* desc)
{
    if (!ready(builder)) {
        return false;
    }

    if (!desc) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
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

/* Parameter copies are construction metadata, never part of hot node records. */
static bool append_owned(
    breeze_builder_t* builder,
    breeze_node_t node,
    const void* parameters,
    size_t size
)
{
    if (!ready(builder)) {
        return false;
    }
    if (!parameters || size == 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    if (!validate_leaf(builder, node)) {
        return false;
    }

    const size_t alignment = _Alignof(max_align_t);
    const size_t padding = (alignment - builder->owned_size % alignment) % alignment;
    if (padding > SIZE_MAX - builder->owned_size ||
        size > SIZE_MAX - builder->owned_size - padding) {
        return breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
    }
    const size_t offset = builder->owned_size + padding;
    owned_parameter_t* entry = breeze_allocate(&builder->allocator, sizeof(*entry));
    if (!entry) {
        return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
    }
    entry->data = breeze_allocate(&builder->allocator, size);
    if (!entry->data) {
        breeze_deallocate(&builder->allocator, entry, sizeof(*entry));
        return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
    }
    memcpy(entry->data, parameters, size);
    if (node.type == BREEZE_NODE_ACTION) {
        node.data.action.desc.parameters = entry->data;
    } else {
        node.data.condition.parameters = entry->data;
    }
    const size_t index = builder->count;
    if (!append(builder, node, false)) {
        breeze_deallocate(&builder->allocator, entry->data, size);
        breeze_deallocate(&builder->allocator, entry, sizeof(*entry));
        return false;
    }
    entry->index = index;
    entry->offset = offset;
    entry->size = size;
    entry->next = builder->owned;
    builder->owned = entry;
    builder->owned_size = offset + size;
    return true;
}

bool breeze_builder_action_copy(
    breeze_builder_t* builder,
    const breeze_action_desc_t* desc,
    size_t size
)
{
    if (!ready(builder)) {
        return false;
    }

    if (!desc) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append_owned(builder, (breeze_node_t) {
        .type = BREEZE_NODE_ACTION,
        .data.action.desc = *desc,
        .data.action.user_state_offset = BREEZE_INVALID_STATE_OFFSET,
    }, desc->parameters, size);
}

bool breeze_builder_condition_copy(
    breeze_builder_t* builder,
    breeze_condition_fn callback,
    const void* parameters,
    size_t size
)
{
    return append_owned(builder, (breeze_node_t) {
        .type = BREEZE_NODE_CONDITION,
        .data.condition = { .callback = callback, .parameters = parameters },
    }, parameters, size);
}

static breeze_error_t copy_owned_to_tree(const breeze_builder_t* builder, breeze_tree_t* tree)
{
    if (!builder->owned) {
        return BREEZE_ERROR_NONE;
    }
    size_t count = 0;
    for (const owned_parameter_t* entry = builder->owned; entry; entry = entry->next) {
        ++count;
    }
    if (count > (SIZE_MAX - sizeof(breeze_owned_parameters_t)) /
        sizeof(breeze_owned_parameter_info_t)) {
        return BREEZE_ERROR_OVERFLOW;
    }
    const size_t base = sizeof(breeze_owned_parameters_t) +
        count * sizeof(breeze_owned_parameter_info_t);
    const size_t alignment = _Alignof(max_align_t);
    const size_t padding = (alignment - base % alignment) % alignment;
    if (padding > SIZE_MAX - base || builder->owned_size > SIZE_MAX - base - padding) {
        return BREEZE_ERROR_OVERFLOW;
    }
    const size_t payload_offset = base + padding;
    const size_t size = payload_offset + builder->owned_size;
    breeze_owned_parameters_t* owned = breeze_allocate(&tree->allocator, size);
    if (!owned) {
        return BREEZE_ERROR_OUT_OF_MEMORY;
    }
    owned->count = count;
    tree->owned_parameters = owned;
    tree->owned_parameters_size = size;
    unsigned char* payload = (unsigned char*)owned + payload_offset;
    /* Builder records are in reverse append order. Fill backwards to
     * obtain a sorted sparse index without sorting or another allocation. */
    size_t next = count;
    for (const owned_parameter_t* entry = builder->owned; entry; entry = entry->next) {
        owned->entries[--next] = (breeze_owned_parameter_info_t){entry->index, entry->size};
        void* data = payload + entry->offset;
        memcpy(data, entry->data, entry->size);
        breeze_node_t* node = &tree->nodes[entry->index];
        if (node->type == BREEZE_NODE_ACTION) {
            node->data.action.desc.parameters = data;
        } else {
            node->data.condition.parameters = data;
        }
    }
    return BREEZE_ERROR_NONE;
}

static bool composite(breeze_builder_t* builder, breeze_node_type_t type, breeze_composite_policy_t policy)
{
    if (policy != BREEZE_COMPOSITE_REACTIVE && policy != BREEZE_COMPOSITE_MEMORY) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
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

bool breeze_builder_random_selector(
    breeze_builder_t* builder, const breeze_random_selector_desc_t* desc
)
{
    if (!desc || !desc->random) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_RANDOM_SELECTOR,
        .data.random_selector.desc = *desc,
    }, true);
}

bool breeze_builder_weighted_selector(
    breeze_builder_t* builder, const breeze_random_selector_desc_t* desc
)
{
    if (!desc || !desc->random) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_WEIGHTED_SELECTOR,
        .data.random_selector.desc = *desc,
    }, true);
}

static bool set_weight(breeze_builder_t* builder, size_t index, double weight)
{
    if (index >= builder->weight_capacity) {
        if (weight == 1.0) {
            return true;
        }
        const size_t capacity = builder->capacity;
        if (capacity > SIZE_MAX / sizeof(double)) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
        }
        double* weights = breeze_resize(&builder->allocator, builder->weights,
            builder->weight_capacity * sizeof(double), capacity * sizeof(double));
        if (!weights) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
        }
        for (size_t i = builder->weight_capacity; i < capacity; ++i) {
            weights[i] = 1.0;
        }
        builder->weights = weights;
        builder->weight_capacity = capacity;
    }
    builder->weights[index] = weight;
    return true;
}

bool breeze_builder_set_child_weight(breeze_builder_t* builder, size_t child, double weight)
{
    if (!ready(builder)) {
        return false;
    }
    if (!isfinite(weight) || weight < 0.0 || !builder->depth) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    const builder_frame_t* frame = &builder->frames[builder->depth - 1u];
    if (builder->nodes[frame->index].type != BREEZE_NODE_WEIGHTED_SELECTOR ||
        child >= frame->child_count) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    size_t index = (size_t)frame->index + 1;
    while (child--) {
        index = builder->nodes[index].subtree_end;
    }
    return set_weight(builder, index, weight);
}

bool breeze_builder_utility_selector(
    breeze_builder_t* builder, const breeze_utility_selector_desc_t* desc
)
{
    if (!desc || (desc->policy != BREEZE_COMPOSITE_MEMORY &&
                  desc->policy != BREEZE_COMPOSITE_REACTIVE) ||
        !isfinite(desc->switch_threshold) || desc->switch_threshold < 0.0 ||
        (desc->policy == BREEZE_COMPOSITE_MEMORY && desc->switch_threshold != 0.0)) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_UTILITY_SELECTOR,
        .data.utility_selector.desc = *desc,
    }, true);
}

static bool set_utility(breeze_builder_t* builder, size_t index,
    breeze_utility_fn callback, const void* parameters, size_t size)
{
    if (index >= builder->utility_capacity) {
        const size_t capacity = builder->capacity;
        if (capacity > SIZE_MAX / sizeof(*builder->utilities)) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
        }
        breeze_utility_entry_t* entries = breeze_resize(&builder->allocator,
            builder->utilities, builder->utility_capacity * sizeof(*entries),
            capacity * sizeof(*entries));
        if (!entries) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
        }
        for (size_t i = builder->utility_capacity; i < capacity; ++i) {
            entries[i] = (breeze_utility_entry_t){0};
        }
        builder->utilities = entries;
        builder->utility_capacity = capacity;
    }
    if (size) {
        void* copy = breeze_allocate(&builder->allocator, size);
        if (!copy) {
            return breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
        }
        memcpy(copy, parameters, size);
        parameters = copy;
    }
    breeze_utility_entry_t* entry = &builder->utilities[index];
    if (entry->owned_size) {
        breeze_deallocate(&builder->allocator, (void*)entry->parameters, entry->owned_size);
    }
    *entry = (breeze_utility_entry_t){callback, parameters, size};
    return true;
}

static bool set_child_utility(breeze_builder_t* builder, size_t child,
    breeze_utility_fn utility, const void* parameters, size_t size)
{
    if (!ready(builder)) {
        return false;
    }
    if (!utility || !builder->depth) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    const builder_frame_t* frame = &builder->frames[builder->depth - 1u];
    if (builder->nodes[frame->index].type != BREEZE_NODE_UTILITY_SELECTOR ||
        child >= frame->child_count) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    size_t index = (size_t)frame->index + 1;
    while (child--) {
        index = builder->nodes[index].subtree_end;
    }
    return set_utility(builder, index, utility, parameters, size);
}

bool breeze_builder_set_child_utility(breeze_builder_t* builder, size_t child,
    breeze_utility_fn utility, const void* parameters)
{
    return set_child_utility(builder, child, utility, parameters, 0);
}

bool breeze_builder_set_child_utility_copy(breeze_builder_t* builder, size_t child,
    breeze_utility_fn utility, const void* parameters, size_t size)
{
    if (!parameters || !size) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return set_child_utility(builder, child, utility, parameters, size);
}

bool breeze_builder_parallel(breeze_builder_t* builder, breeze_parallel_policy_t policy)
{
    if (policy != BREEZE_PARALLEL_ALL && policy != BREEZE_PARALLEL_ANY) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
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
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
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

bool breeze_builder_repeat_forever(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_REPEAT_FOREVER }, true);
}

bool breeze_builder_repeat_until_failure(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_REPEAT_UNTIL_FAILURE }, true);
}

bool breeze_builder_retry_until_success(breeze_builder_t* builder)
{
    return append(builder, (breeze_node_t) { .type = BREEZE_NODE_RETRY_UNTIL_SUCCESS }, true);
}

bool breeze_builder_timeout(breeze_builder_t* builder, size_t ticks)
{
    if (ticks == 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_TIMEOUT,
        .data.timeout_ticks = ticks,
    }, true);
}

bool breeze_builder_timeout_time(
    breeze_builder_t* builder,
    double duration,
    breeze_clock_fn clock,
    const void* parameters
)
{
    if (!clock || !isfinite(duration) || duration < 0.0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_TIMEOUT_TIME,
        .data.timeout_time = {duration, clock, parameters},
    }, true);
}

bool breeze_builder_cooldown(breeze_builder_t* builder, size_t ticks)
{
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_COOLDOWN,
        .data.cooldown_ticks = ticks,
    }, true);
}

bool breeze_builder_cooldown_time(
    breeze_builder_t* builder,
    double duration,
    breeze_clock_fn clock,
    const void* parameters
)
{
    if (!clock || !isfinite(duration) || duration < 0.0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append(builder, (breeze_node_t) {
        .type = BREEZE_NODE_COOLDOWN_TIME,
        .data.cooldown_time = {duration, clock, parameters},
    }, true);
}

bool breeze_builder_end(breeze_builder_t* builder)
{
    if (!ready(builder)) {
        return false;
    }

    if (builder->depth == 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    const builder_frame_t* frame = &builder->frames[builder->depth - 1u];

    if (frame->child_count == 0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
    }

    if (builder->nodes[frame->index].type == BREEZE_NODE_UTILITY_SELECTOR) {
        for (size_t child = (size_t)frame->index + 1; child < builder->count;
             child = builder->nodes[child].subtree_end) {
            if (child >= builder->utility_capacity || !builder->utilities[child].callback) {
                return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
            }
        }
    }
    builder->nodes[frame->index].subtree_end = (breeze_node_index_t)builder->count;
    --builder->depth;
    return true;
}

/* Replay the validated topology through the normal builder invariants.
 * Finalization recomputes state offsets and the stateful-node index. */
static bool append_subtree(
    breeze_builder_t* builder,
    const breeze_tree_t* tree,
    breeze_node_index_t index,
    size_t* owned_cursor,
    size_t* metadata_cursor
)
{
    breeze_node_t node = tree->nodes[index];
    const breeze_node_index_t end = node.subtree_end;
    const bool open = end != index + 1u;
    if (node.type == BREEZE_NODE_ACTION) {
        node.data.action.user_state_offset = BREEZE_INVALID_STATE_OFFSET;
    } else if (node.type == BREEZE_NODE_PARALLEL) {
        node.data.parallel.child_count = 0;
    } else if (node.type == BREEZE_NODE_RANDOM_SELECTOR ||
               node.type == BREEZE_NODE_WEIGHTED_SELECTOR) {
        node.data.random_selector.child_count = 0;
    } else if (node.type == BREEZE_NODE_UTILITY_SELECTOR) {
        node.data.utility_selector.child_count = 0;
    }
    const breeze_owned_parameters_t* owned = tree->owned_parameters;
    if (owned && *owned_cursor < owned->count &&
        owned->entries[*owned_cursor].index == index) {
        const void* parameters = node.type == BREEZE_NODE_ACTION ?
            node.data.action.desc.parameters : node.data.condition.parameters;
        if (!append_owned(builder, node, parameters, owned->entries[*owned_cursor].size)) {
            return false;
        }
        ++*owned_cursor;
    } else if (!append(builder, node, open)) {
        return false;
    }
    const breeze_tree_metadata_t* metadata = tree->metadata;
    if (metadata && *metadata_cursor < metadata->count &&
        metadata->entries[*metadata_cursor].index == index) {
        const breeze_node_metadata_t* entry = &metadata->entries[*metadata_cursor];
        if (!breeze_builder_set_node_name(builder, entry->name) ||
            !breeze_builder_set_node_id(builder, entry->id)) {
            return false;
        }
        ++*metadata_cursor;
    }
    if (open) {
        for (breeze_node_index_t child = index + 1u; child < end;
             child = tree->nodes[child].subtree_end) {
            const size_t destination = builder->count;
            if (!append_subtree(builder, tree, child, owned_cursor, metadata_cursor)) {
                return false;
            }
            if (node.type == BREEZE_NODE_UTILITY_SELECTOR) {
                const breeze_utility_entry_t* entry = &tree->utilities[child];
                if (!set_utility(builder, destination, entry->callback,
                        entry->parameters, entry->owned_size)) {
                    return false;
                }
            }
            if (node.type == BREEZE_NODE_WEIGHTED_SELECTOR && tree->weights &&
                !set_weight(builder, destination, tree->weights[child])) {
                return false;
            }
        }
        return breeze_builder_end(builder);
    }
    return true;
}

bool breeze_builder_append_tree(breeze_builder_t* builder, const breeze_tree_t* tree)
{
    if (!ready(builder)) {
        return false;
    }
    if (!tree) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    size_t owned_cursor = 0;
    size_t metadata_cursor = 0;
    return append_subtree(builder, tree, 0, &owned_cursor, &metadata_cursor);
}

breeze_tree_t* breeze_builder_build(breeze_builder_t* builder)
{
    const breeze_allocator_t allocator = breeze_allocator_default();
    return breeze_builder_build_with_allocator(builder, &allocator);
}

breeze_tree_t* breeze_builder_build_with_allocator(
    breeze_builder_t* builder,
    const breeze_allocator_t* allocator
)
{
    if (!ready(builder)) {
        return NULL;
    }

    if (!breeze_allocator_is_valid(allocator)) {
        breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
        return NULL;
    }

    if (builder->depth != 0 || builder->count == 0) {
        breeze_builder_fail(builder, BREEZE_ERROR_INVALID_STRUCTURE);
        return NULL;
    }

    breeze_tree_t* tree = NULL;
    const breeze_error_t error = breeze_tree_create_with_allocator(
        builder->nodes, builder->count, allocator, &tree
    );

    if (error != BREEZE_ERROR_NONE) {
        breeze_builder_fail(builder, error);
        return NULL;
    }

    const breeze_error_t owned_error = copy_owned_to_tree(builder, tree);
    if (owned_error != BREEZE_ERROR_NONE) {
        breeze_tree_destroy(tree);
        breeze_builder_fail(builder, owned_error);
        return NULL;
    }

    const breeze_error_t metadata_error = copy_metadata_to_tree(builder, tree);
    if (metadata_error != BREEZE_ERROR_NONE) {
        breeze_tree_destroy(tree);
        breeze_builder_fail(builder, metadata_error);
        return NULL;
    }

    if (builder->utilities) {
        if (tree->node_count > SIZE_MAX / sizeof(*tree->utilities)) {
            breeze_tree_destroy(tree);
            breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
            return NULL;
        }
        tree->utilities = breeze_allocate(&tree->allocator,
            tree->node_count * sizeof(*tree->utilities));
        if (!tree->utilities) {
            breeze_tree_destroy(tree);
            breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
            return NULL;
        }
        for (size_t i = 0; i < tree->node_count; ++i) {
            tree->utilities[i] = (breeze_utility_entry_t){0};
        }
        for (size_t i = 0; i < tree->node_count && i < builder->utility_capacity; ++i) {
            breeze_utility_entry_t entry = builder->utilities[i];
            if (entry.owned_size) {
                void* copy = breeze_allocate(&tree->allocator, entry.owned_size);
                if (!copy) {
                    breeze_tree_destroy(tree);
                    breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
                    return NULL;
                }
                memcpy(copy, entry.parameters, entry.owned_size);
                entry.parameters = copy;
            }
            tree->utilities[i] = entry;
        }
    }
    if (builder->weights) {
        if (tree->node_count > SIZE_MAX / sizeof(double)) {
            breeze_tree_destroy(tree);
            breeze_builder_fail(builder, BREEZE_ERROR_OVERFLOW);
            return NULL;
        }
        tree->weights = breeze_allocate(&tree->allocator, tree->node_count * sizeof(double));
        if (!tree->weights) {
            breeze_tree_destroy(tree);
            breeze_builder_fail(builder, BREEZE_ERROR_OUT_OF_MEMORY);
            return NULL;
        }
        for (size_t i = 0; i < tree->node_count; ++i) {
            tree->weights[i] = i < builder->weight_capacity ? builder->weights[i] : 1.0;
        }
    }
    return tree;
}
