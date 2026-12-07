// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    size_t ticks;
    size_t exits;
} agent_t;

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    ++((agent_t*)context)->ticks;
    return BREEZE_RUNNING;
}

static void leave(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)parameters;
    (void)state;
    if (reason == BREEZE_EXIT_ABORTED) {
        ++((agent_t*)context)->exits;
    }
}

/* Only access initialized, live slots. The caller validates bounds and owns
 * synchronization. Disjoint ranges can later be dispatched by a job system. */
static bool tick_range(const breeze_batch_storage_t* view, size_t first, size_t end,
                       breeze_batch_result_t* results)
{
    if (breeze_tick_range(view, first, end - first, results) != BREEZE_ERROR_NONE) {
        return false;
    }
    for (size_t j = 0; j < end - first; ++j) {
        if (results[j].error != BREEZE_ERROR_NONE || results[j].status != BREEZE_RUNNING) {
            return false;
        }
    }
    return true;
}

int main(void)
{
    enum { COUNT = 101, BLOCK = 16, FRAMES = 10 };
    agent_t agents[COUNT] = {0};
    breeze_builder_t* builder = breeze_builder_create();
    breeze_tree_t* tree = NULL;
    unsigned char* storage = NULL;
    size_t stride = 0;
    size_t initialized = 0;
    bool ok = false;
    const breeze_action_desc_t action = {.tick = tick, .exit = leave};
    if (!builder || !breeze_builder_action(builder, &action)) {
        goto cleanup;
    }
    tree = breeze_builder_build(builder);
    stride = breeze_instance_get_storage_stride(tree);
    if (!stride || COUNT > SIZE_MAX / stride ||
        breeze_instance_get_storage_alignment(tree) > _Alignof(max_align_t)) {
        goto cleanup;
    }
    storage = malloc(COUNT * stride);
    if (!storage) {
        goto cleanup;
    }
    for (; initialized < COUNT; ++initialized) {
        if (!breeze_instance_init(tree, &agents[initialized],
                storage + initialized * stride, stride)) {
            goto cleanup;
        }
    }
    const breeze_batch_storage_t view = {storage, stride, COUNT};
    breeze_batch_result_t results[BLOCK];
    for (size_t frame = 0; frame < FRAMES; ++frame) {
        for (size_t first = 0; first < COUNT; first += BLOCK) {
            const size_t remaining = COUNT - first;
            const size_t end = first + (remaining < BLOCK ? remaining : BLOCK);
            if (!tick_range(&view, first, end, results)) {
                goto cleanup;
            }
        }
    }
    ok = true;
cleanup:
    for (size_t i = 0; i < initialized; ++i) {
        breeze_instance_destroy((void*)(storage + i * stride));
        if (agents[i].ticks != FRAMES || agents[i].exits != 1) {
            ok = false;
        }
    }
    free(storage);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
    if (!ok) {
        fputs("Dense population example failed\n", stderr);
        return EXIT_FAILURE;
    }
    printf("Dense population: %d slots, stride=%zu bytes, %d ticks, %d cancellations\n",
        COUNT, stride, COUNT * FRAMES, COUNT);
    return EXIT_SUCCESS;
}
