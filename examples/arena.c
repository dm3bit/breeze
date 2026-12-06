// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <breeze_inspect.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned char* memory;
    size_t capacity;
    size_t used;
    size_t live;
    size_t bytes;
    size_t peak;
} arena_t;

static void* arena_allocate(void* context, size_t size)
{
    arena_t* arena = context;
    const size_t alignment = _Alignof(max_align_t);
    const size_t remainder = arena->used % alignment;
    const size_t padding = remainder ? alignment - remainder : 0;
    if (!size || padding > arena->capacity - arena->used ||
        size > arena->capacity - arena->used - padding) {
        return NULL;
    }
    unsigned char* result = arena->memory + arena->used + padding;
    arena->used += padding + size;
    ++arena->live;
    arena->bytes += size;
    if (arena->used > arena->peak) {
        arena->peak = arena->used;
    }
    return result;
}

/* Logical release; physical storage is recovered only at arena reset. */
static void arena_release(void* context, void* pointer, size_t size)
{
    arena_t* arena = context;
    (void)pointer;
    --arena->live;
    arena->bytes -= size;
}

static void* arena_resize(void* context, void* pointer, size_t old_size, size_t new_size)
{
    void* result = arena_allocate(context, new_size);
    if (result) {
        memcpy(result, pointer, old_size < new_size ? old_size : new_size);
        arena_release(context, pointer, old_size);
    }
    return result;
}

static bool arena_reset(arena_t* arena)
{
    if (arena->live || arena->bytes) {
        return false;
    }
    memset(arena->memory, 0xa5, arena->capacity);
    arena->used = 0;
    return true;
}

static breeze_allocator_t arena_allocator(arena_t* arena)
{
    return (breeze_allocator_t){arena, arena_allocate, arena_resize, arena_release};
}

static bool enabled(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}

static bool run(void)
{
    arena_t temporary = {.capacity = 65536};
    arena_t persistent = {.capacity = 65536};
    breeze_builder_t* builder = NULL;
    breeze_tree_t* source = NULL;
    breeze_tree_t* tree = NULL;
    breeze_instance_t* instance = NULL;
    bool ok = false;
    temporary.memory = malloc(temporary.capacity);
    persistent.memory = malloc(persistent.capacity);
    if (!temporary.memory || !persistent.memory) {
        goto cleanup;
    }
    const breeze_allocator_t a = arena_allocator(&temporary);
    const breeze_allocator_t b = arena_allocator(&persistent);
    const bool value = true;
    builder = breeze_builder_create_with_allocator(&a);
    if (!builder || !breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY)) {
        goto cleanup;
    }
    for (size_t i = 0; i < 40; ++i) {
        if (!breeze_builder_condition_copy(builder, enabled, &value, sizeof(value)) ||
            !breeze_builder_set_node_name(builder, "Enabled")) {
            goto cleanup;
        }
    }
    if (!breeze_builder_end(builder)) {
        goto cleanup;
    }
    source = breeze_builder_build_with_allocator(builder, &a);
    if (!source) {
        goto cleanup;
    }
    breeze_builder_reset(builder);
    if (!breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL) ||
        !breeze_builder_append_tree(builder, source) ||
        !breeze_builder_append_tree(builder, source) ||
        !breeze_builder_end(builder)) {
        goto cleanup;
    }
    breeze_tree_destroy(source);
    source = NULL;
    tree = breeze_builder_build_with_allocator(builder, &b);
    if (!tree || arena_reset(&temporary) || arena_reset(&persistent)) {
        goto cleanup;
    }
    breeze_builder_destroy(builder);
    builder = NULL;
    if (!arena_reset(&temporary)) {
        goto cleanup;
    }
    /* Reuse and overwrite the temporary arena before executing the tree. */
    builder = breeze_builder_create_with_allocator(&a);
    if (!builder) {
        goto cleanup;
    }
    breeze_builder_destroy(builder);
    builder = NULL;
    breeze_node_info_t info;
    breeze_status_t status;
    instance = breeze_instance_create(tree, NULL);
    if (!instance || breeze_tree_get_node_count(tree) != 83 ||
        breeze_tree_inspect_node(tree, 2, &info) != BREEZE_ERROR_NONE ||
        !info.name || strcmp(info.name, "Enabled") ||
        breeze_tick(instance, &status) != BREEZE_ERROR_NONE || status != BREEZE_SUCCESS) {
        goto cleanup;
    }
    printf("Arena: 83 nodes, temporary peak=%zu bytes, persistent used=%zu bytes, live=%zu bytes\n",
        temporary.peak, persistent.used, persistent.bytes);
    /* Exercise failed resize without losing the original allocation. */
    unsigned char* block = arena_allocate(&temporary, 16);
    if (!block) {
        goto cleanup;
    }
    memset(block, 0x5a, 16);
    void* failed = arena_resize(&temporary, block, 16, temporary.capacity);
    if (failed) {
        arena_release(&temporary, failed, temporary.capacity);
        goto cleanup;
    }
    bool preserved = true;
    for (size_t i = 0; i < 16; ++i) {
        preserved = preserved && block[i] == 0x5a;
    }
    arena_release(&temporary, block, 16);
    if (!preserved || !arena_reset(&temporary)) {
        goto cleanup;
    }
    /* Exhaust a real builder using a small independent arena. */
    arena_t small = {.memory = temporary.memory, .capacity = 4096};
    const breeze_allocator_t limited = arena_allocator(&small);
    builder = breeze_builder_create_with_allocator(&limited);
    if (builder) {
        bool appended = breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY);
        for (size_t i = 0; appended && i < 4096; ++i) {
            appended = breeze_builder_condition_copy(builder, enabled, &value, sizeof(value));
        }
        const bool exhausted = !appended &&
            breeze_builder_get_error(builder) == BREEZE_ERROR_OUT_OF_MEMORY;
        breeze_builder_destroy(builder);
        builder = NULL;
        if (!exhausted || small.live || small.bytes || !arena_reset(&small)) {
            goto cleanup;
        }
    } else if (small.live || small.bytes) {
        goto cleanup;
    }
    ok = true;
cleanup:
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    breeze_tree_destroy(source);
    breeze_builder_destroy(builder);
    ok = ok && !temporary.live && !temporary.bytes && !persistent.live && !persistent.bytes;
    if (ok) {
        ok = arena_reset(&persistent);
    }
    free(temporary.memory);
    free(persistent.memory);
    return ok;
}

int main(void)
{
    if (!run()) {
        fprintf(stderr, "Arena example failed\n");
        return EXIT_FAILURE;
    }
    puts("Arena lifecycle, exhaustion and reset: OK");
    return EXIT_SUCCESS;
}
