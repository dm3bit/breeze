// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    const breeze_tree_t* tree;
    unsigned char* storage;
    size_t* free_slots;
    breeze_instance_t** instances;
    size_t capacity;
    size_t stride;
    size_t free_count;
} pool_t;

static void pool_destroy(pool_t* pool)
{
    if (pool->instances) {
        for (size_t i = 0; i < pool->capacity; ++i) {
            breeze_instance_destroy(pool->instances[i]);
        }
    }
    free(pool->instances);
    free(pool->free_slots);
    free(pool->storage);
    *pool = (pool_t){0};
}

static bool pool_init(pool_t* pool, const breeze_tree_t* tree, size_t capacity)
{
    const size_t size = breeze_instance_get_storage_size(tree);
    const size_t alignment = breeze_instance_get_storage_alignment(tree);
    if (!size || !alignment || !capacity || alignment > _Alignof(max_align_t)) {
        return false;
    }
    const size_t remainder = size % alignment;
    const size_t padding = remainder ? alignment - remainder : 0;
    if (size > SIZE_MAX - padding) {
        return false;
    }
    const size_t stride = size + padding;
    if (capacity > SIZE_MAX / stride || capacity > SIZE_MAX / sizeof(size_t) ||
        capacity > SIZE_MAX / sizeof(breeze_instance_t*)) {
        return false;
    }
    pool->tree = tree;
    pool->capacity = capacity;
    pool->stride = stride;
    pool->storage = malloc(stride * capacity);
    pool->free_slots = malloc(capacity * sizeof(*pool->free_slots));
    pool->instances = malloc(capacity * sizeof(*pool->instances));
    if (pool->instances) {
        for (size_t i = 0; i < capacity; ++i) {
            pool->instances[i] = NULL;
        }
    }
    if (!pool->storage || !pool->free_slots || !pool->instances) {
        pool_destroy(pool);
        return false;
    }
    for (size_t i = 0; i < capacity; ++i) {
        pool->free_slots[i] = capacity - 1 - i;
    }
    pool->free_count = capacity;
    return true;
}

/* Slot handles avoid pointer subtraction on foreign pointers. Single-threaded;
 * release is only permitted outside callbacks, for a currently live slot. */
static bool pool_acquire(pool_t* pool, void* context, size_t* slot)
{
    if (!pool->free_count) {
        return false;
    }
    const size_t index = pool->free_slots[pool->free_count - 1];
    breeze_instance_t* instance = breeze_instance_init(
        pool->tree, context, pool->storage + index * pool->stride, pool->stride
    );
    if (!instance) {
        return false;
    }
    --pool->free_count;
    pool->instances[index] = instance;
    *slot = index;
    return true;
}

static bool pool_release(pool_t* pool, size_t slot)
{
    if (slot >= pool->capacity || !pool->instances[slot]) {
        return false;
    }
    breeze_instance_destroy(pool->instances[slot]);
    pool->instances[slot] = NULL;
    pool->free_slots[pool->free_count++] = slot;
    return true;
}

typedef struct {
    unsigned generation;
    unsigned ticks;
    unsigned exits;
    bool valid;
} agent_t;

static void enter(void* context, const void* parameters, void* state)
{
    (void)parameters;
    agent_t* agent = context;
    *(unsigned*)state = agent->generation;
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)parameters;
    agent_t* agent = context;
    agent->valid = agent->valid && *(unsigned*)state == agent->generation;
    ++agent->ticks;
    return BREEZE_RUNNING;
}

static void leave(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)parameters;
    agent_t* agent = context;
    agent->valid = agent->valid && *(unsigned*)state == agent->generation &&
        reason == BREEZE_EXIT_ABORTED;
    ++agent->exits;
}

static bool run(void)
{
    enum { CAPACITY = 64, ROUNDS = 16 };
    agent_t agents[CAPACITY] = {0};
    pool_t pool = {0};
    breeze_builder_t* builder = breeze_builder_create();
    breeze_tree_t* tree = NULL;
    bool ok = false;
    size_t lifetimes = 0;
    const breeze_action_desc_t action = {
        .enter = enter, .tick = tick, .exit = leave,
        .state_size = sizeof(unsigned), .state_alignment = _Alignof(unsigned),
    };
    if (!builder || !breeze_builder_action(builder, &action)) {
        goto cleanup;
    }
    tree = breeze_builder_build(builder);
    if (!tree || pool_init(&pool, tree, 0) || pool_init(&pool, tree, SIZE_MAX) ||
        !pool_init(&pool, tree, CAPACITY)) {
        goto cleanup;
    }
    for (size_t round = 0; round < ROUNDS; ++round) {
        for (size_t i = 0; i < CAPACITY; ++i) {
            if (!pool.instances[i]) {
                agents[i] = (agent_t){.generation = (unsigned)(++lifetimes), .valid = true};
                size_t slot;
                if (!pool_acquire(&pool, &agents[i], &slot) || slot != i) {
                    goto cleanup;
                }
            }
        }
        size_t rejected = SIZE_MAX;
        if (pool_acquire(&pool, NULL, &rejected) || rejected != SIZE_MAX) {
            goto cleanup;
        }
        for (size_t i = 0; i < CAPACITY; ++i) {
            breeze_status_t status;
            if (breeze_tick(pool.instances[i], &status) != BREEZE_ERROR_NONE ||
                status != BREEZE_RUNNING || !agents[i].valid) {
                goto cleanup;
            }
        }
        /* Release in descending order so the LIFO free list returns ascending slots. */
        for (size_t i = CAPACITY; i-- > 0;) {
            if (round + 1 == ROUNDS || i % 4 == round % 4) {
                if (!pool_release(&pool, i) || pool_release(&pool, i) ||
                    !agents[i].valid || agents[i].exits != 1 || !agents[i].ticks) {
                    goto cleanup;
                }
            }
        }
    }
    if (pool.free_count != CAPACITY || pool_release(&pool, CAPACITY) || lifetimes != 304) {
        goto cleanup;
    }
    printf("Pool: %d slots, stride=%zu bytes, backing=%zu bytes, %zu lifetimes, %d ticks\n",
        CAPACITY, pool.stride, pool.stride * CAPACITY, lifetimes, CAPACITY * ROUNDS);
    ok = true;
cleanup:
    pool_destroy(&pool);
    breeze_tree_destroy(tree);
    breeze_builder_destroy(builder);
    return ok;
}

int main(void)
{
    if (!run()) {
        fprintf(stderr, "Pool example failed\n");
        return EXIT_FAILURE;
    }
    puts("Pool exhaustion, cancellation and slot reuse: OK");
    return EXIT_SUCCESS;
}
