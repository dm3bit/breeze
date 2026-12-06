// SPDX-License-Identifier: MIT
/* Phased cancellation benchmark: activation and validation are not timed. */
#include "tree.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    size_t aborted;
    size_t next_id;
    bool preempt;
    bool replacement_active;
    bool require_replacement;
} context_t;

static void require(bool condition)
{
    if (!condition) {
        fputs("cancellation benchmark invariant failed\n", stderr);
        exit(EXIT_FAILURE);
    }
}

static bool yes(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static bool wants_replacement(void* context, const void* parameters)
{
    (void)parameters;
    return ((context_t*)context)->preempt;
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static breeze_status_t success(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

static void target_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)state;
    context_t* ctx = context;
    require(reason == BREEZE_EXIT_ABORTED);
    require(!ctx->require_replacement || ctx->replacement_active);
    require(*(const size_t*)parameters == ctx->next_id);
    ++ctx->next_id;
    ++ctx->aborted;
}

static void replacement_enter(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    context_t* ctx = context;
    require(!ctx->replacement_active);
    ctx->replacement_active = true;
}

static void replacement_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)parameters;
    (void)state;
    context_t* ctx = context;
    require(reason == BREEZE_EXIT_ABORTED && ctx->replacement_active);
    ctx->replacement_active = false;
}

static void add_running(breeze_builder_t* builder, const size_t* id)
{
    const breeze_action_desc_t desc = {.tick = running, .exit = target_exit, .parameters = id};
    require(breeze_builder_action(builder, &desc));
}

static void add_target(breeze_builder_t* builder, const char* kind, size_t width, const size_t* ids)
{
    if (strcmp(kind, "conditions") == 0) {
        require(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
        for (size_t i = 1; i < width; ++i) {
            require(breeze_builder_condition(builder, yes, NULL));
        }
        add_running(builder, &ids[0]);
        require(breeze_builder_end(builder));
    } else if (strcmp(kind, "actions") == 0) {
        require(breeze_builder_selector(builder, BREEZE_COMPOSITE_MEMORY));
        for (size_t i = 0; i < width; ++i) {
            add_running(builder, &ids[i]);
        }
        require(breeze_builder_end(builder));
    } else if (strcmp(kind, "parallel_sparse") == 0 || strcmp(kind, "parallel_dense") == 0) {
        const bool dense = strcmp(kind, "parallel_dense") == 0;
        const breeze_action_desc_t completed = {.tick = success};
        require(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
        add_running(builder, &ids[0]);
        for (size_t i = 1; i < width; ++i) {
            if (dense) {
                add_running(builder, &ids[i]);
            } else {
                require(breeze_builder_action(builder, &completed));
            }
        }
        require(breeze_builder_end(builder));
    } else if (strcmp(kind, "nested") == 0) {
        /* Eight nested memory selectors, with inactive siblings at each level. */
        const size_t depth = 8;
        for (size_t i = 0; i < depth; ++i) {
            require(breeze_builder_selector(builder, BREEZE_COMPOSITE_MEMORY));
        }
        add_running(builder, &ids[0]);
        size_t next = 1;
        for (size_t i = 0; i < depth; ++i) {
            const size_t siblings = (width - 1) / depth + (i < (width - 1) % depth ? 1u : 0u);
            for (size_t j = 0; j < siblings; ++j) {
                add_running(builder, &ids[next++]);
            }
            require(breeze_builder_end(builder));
        }
        require(next == width);
    } else {
        require(false);
    }
}

static breeze_tree_t* build_tree(const char* kind, size_t width, const size_t* ids, bool preempt)
{
    breeze_builder_t* builder = breeze_builder_create();
    require(builder != NULL);
    if (preempt) {
        const breeze_action_desc_t replacement = {
            .enter = replacement_enter, .tick = running, .exit = replacement_exit,
        };
        require(breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE));
        require(breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE));
        require(breeze_builder_condition(builder, wants_replacement, NULL));
        require(breeze_builder_action(builder, &replacement));
        require(breeze_builder_end(builder));
    }
    add_target(builder, kind, width, ids);
    if (preempt) {
        require(breeze_builder_end(builder));
    }
    breeze_tree_t* tree = breeze_builder_build(builder);
    breeze_builder_destroy(builder);
    require(tree != NULL);
    return tree;
}

static void tick_running(breeze_instance_t* instance)
{
    breeze_status_t status;
    require(breeze_tick(instance, &status) == BREEZE_ERROR_NONE);
    require(status == BREEZE_RUNNING);
}

static struct timespec now(void)
{
    struct timespec ts;
    require(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return ts;
}

static double elapsed_ns(struct timespec start, struct timespec end)
{
    return (double)(end.tv_sec - start.tv_sec) * 1e9 + (double)(end.tv_nsec - start.tv_nsec);
}

static size_t parse_number(const char* arg, size_t min, size_t max)
{
    char* end = NULL;
    const unsigned long number = strtoul(arg, &end, 10);
    require(arg[0] >= '0' && arg[0] <= '9' && *end == '\0' && number >= min && number <= max);
    return (size_t)number;
}

int main(int argc, char** argv)
{
    if (argc != 5) {
        fputs("usage: bench_cancel MODE WORKLOAD WIDTH COUNT\n", stderr);
        return EXIT_FAILURE;
    }
    const char* mode = argv[1];
    const char* kind = argv[2];
    const bool preempt = strcmp(mode, "preempt") == 0;
    const bool idle = strcmp(mode, "abort_idle") == 0;
    require(preempt || idle || strcmp(mode, "abort_running") == 0);
    const size_t width = parse_number(argv[3], 1, 4096);
    const size_t count = parse_number(argv[4], 1, 16384);
    size_t* ids = malloc(width * sizeof(*ids));
    context_t* contexts = calloc(count, sizeof(*contexts));
    breeze_instance_t** instances = calloc(count, sizeof(*instances));
    require(ids && contexts && instances);
    for (size_t i = 0; i < width; ++i) {
        ids[i] = i;
    }
    breeze_tree_t* tree = build_tree(kind, width, ids, preempt);
    const size_t root = preempt ? 4u : 0u;
    const size_t end = tree->nodes[root].subtree_end;
    size_t stateful = 0;
    for (size_t i = root; i < end; ++i) {
        if (tree->nodes[i].state_offset != BREEZE_INVALID_STATE_OFFSET) {
            ++stateful;
        }
    }
    const size_t active = idle ? 0u : strcmp(kind, "parallel_dense") == 0 ? width : 1u;
    printf("mode,workload,width,count,nodes,stateful_nodes,active_actions,state_bytes\n");
    printf("%s,%s,%zu,%zu,%zu,%zu,%zu,%zu\n", mode, kind, width, count, end-root, stateful, active,
        breeze_tree_get_instance_memory_size(tree));
    puts("sample,operations,elapsed_ns");
    for (size_t i = 0; i < count; ++i) {
        instances[i] = breeze_instance_create(tree, &contexts[i]);
        require(instances[i] != NULL);
    }
    for (size_t sample = 0; sample <= 7; ++sample) {
        for (size_t i = 0; i < count; ++i) {
            contexts[i] = (context_t){0};
            if (!idle) {
                tick_running(instances[i]);
            }
            contexts[i].preempt = preempt;
            contexts[i].require_replacement = preempt;
        }
        const struct timespec start = now();
        if (preempt) {
            for (size_t i = 0; i < count; ++i) {
                tick_running(instances[i]);
            }
        } else {
            for (size_t i = 0; i < count; ++i) {
                require(breeze_instance_abort(instances[i]) == BREEZE_ERROR_NONE);
            }
        }
        const struct timespec end_time = now();
        for (size_t i = 0; i < count; ++i) {
            require(contexts[i].aborted == active);
            require(contexts[i].replacement_active == preempt);
            if (preempt) {
                require(breeze_instance_abort(instances[i]) == BREEZE_ERROR_NONE);
                require(!contexts[i].replacement_active && contexts[i].aborted == active);
            }
        }
        /* Outside timing: prove idempotence and successful reactivation. */
        require(breeze_instance_abort(instances[0]) == BREEZE_ERROR_NONE);
        require(contexts[0].aborted == active);
        contexts[0] = (context_t){0};
        tick_running(instances[0]);
        require(breeze_instance_abort(instances[0]) == BREEZE_ERROR_NONE);
        require(contexts[0].aborted == (strcmp(kind, "parallel_dense") == 0 ? width : 1u));
        if (sample != 0) {
            printf("%zu,%zu,%.0f\n", sample, count, elapsed_ns(start, end_time));
        }
    }
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy(instances[i]);
    }
    breeze_tree_destroy(tree);
    free(instances);
    free(contexts);
    free(ids);
    return EXIT_SUCCESS;
}
