// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "ubench.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIN_TICKS 4096u

typedef enum { RUNNING, MEMORY, REACTIVE, PARALLEL, GUARD } workload_t;
typedef struct {
    unsigned phase;
    unsigned attempts;
    unsigned shots;
    unsigned track_aborts;
} agent_t;
typedef struct { unsigned elapsed; } action_state_t;

static const char* const names[] = {"running", "memory", "reactive", "parallel", "guard"};
static const unsigned move_duration = 3;
static const unsigned track_duration = 10;
static breeze_tree_t* tree;
static breeze_instance_t** instances;
static agent_t* agents;
static size_t* order;
static size_t count;
static size_t sweeps;
static workload_t workload;
static volatile breeze_status_t status_sink;

static bool yes(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static bool visible(void* context, const void* parameters)
{
    (void)parameters;
    return ((agent_t*)context)->phase < 16u;
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static breeze_status_t path(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    agent_t* agent = context;
    agent->attempts ^= 1u;
    return agent->attempts ? BREEZE_FAILURE : BREEZE_SUCCESS;
}

static void enter(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(action_state_t*)state = (action_state_t){0};
}

static breeze_status_t timed(void* context, const void* parameters, void* state)
{
    (void)context;
    action_state_t* action = state;
    return ++action->elapsed == *(const unsigned*)parameters ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static void timed_exit(
    void* context,
    const void* parameters,
    void* state,
    breeze_exit_reason_t reason
)
{
    (void)state;
    if (parameters == &track_duration && reason == BREEZE_EXIT_ABORTED) {
        ++((agent_t*)context)->track_aborts;
    }
}

static breeze_status_t fire(void* context, const void* parameters, void* state)
{
    (void)parameters;
    (void)state;
    ++((agent_t*)context)->shots;
    return BREEZE_SUCCESS;
}

static void add_action(breeze_builder_t* builder, breeze_action_tick_fn tick)
{
    const breeze_action_desc_t desc = {.tick = tick};
    breeze_builder_action(builder, &desc);
}

static void add_timed(breeze_builder_t* builder, const unsigned* duration)
{
    const breeze_action_desc_t desc = {
        .enter = enter, .tick = timed, .exit = timed_exit, .parameters = duration,
        .state_size = sizeof(action_state_t), .state_alignment = _Alignof(action_state_t),
    };
    breeze_builder_action(builder, &desc);
}

static breeze_tree_t* make_tree(workload_t kind)
{
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return NULL;
    }
    switch (kind) {
    case RUNNING:
        add_action(builder, running);
        break;
    case MEMORY:
        breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY);
        for (unsigned i = 0; i < 64u; ++i) {
            breeze_builder_condition(builder, yes, NULL);
        }
        add_action(builder, running);
        breeze_builder_end(builder);
        break;
    case REACTIVE:
    case GUARD:
        breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_sequence(builder, BREEZE_COMPOSITE_REACTIVE);
        breeze_builder_condition(builder, visible, NULL);
        if (kind == GUARD) {
            breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL);
            breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY);
            breeze_builder_retry(builder, 3);
            add_action(builder, path);
            breeze_builder_end(builder);
            add_timed(builder, &move_duration);
            breeze_builder_repeat(builder, 2);
            add_action(builder, fire);
            breeze_builder_end(builder);
            breeze_builder_end(builder);
            add_timed(builder, &track_duration);
            breeze_builder_end(builder);
        } else {
            add_action(builder, running);
        }
        breeze_builder_end(builder);
        add_action(builder, running);
        breeze_builder_end(builder);
        break;
    case PARALLEL:
        breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL);
        for (unsigned i = 0; i < 8u; ++i) {
            add_action(builder, running);
        }
        breeze_builder_end(builder);
        break;
    }
    breeze_tree_t* result = breeze_builder_build(builder);
    if (!result) {
        fprintf(
            stderr,
            "Tree build failed: %s\n",
            breeze_error_string(breeze_builder_get_error(builder))
        );
    }
    breeze_builder_destroy(builder);
    return result;
}

static uint32_t random_next(uint32_t* seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static bool prepare(bool shuffled)
{
    tree = make_tree(workload);
    instances = calloc(count, sizeof(*instances));
    agents = calloc(count, sizeof(*agents));
    order = malloc(count * sizeof(*order));
    if (!tree || !instances || !agents || !order) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        agents[i].phase = (unsigned)(i % 32u);
        instances[i] = breeze_instance_create(tree, &agents[i]);
        if (!instances[i]) {
            return false;
        }
        order[i] = i;
    }
    if (shuffled) {
        uint32_t seed = UINT32_C(0x9e3779b9);
        for (size_t i = count; i > 1; --i) {
            const size_t j = (size_t)random_next(&seed) % i;
            const size_t tmp = order[i - 1];
            order[i - 1] = order[j];
            order[j] = tmp;
        }
    }
    return true;
}

static void cleanup(void)
{
    if (instances) {
        for (size_t i = 0; i < count; ++i) {
            breeze_instance_destroy(instances[i]);
        }
    }
    free(order);
    free(agents);
    free(instances);
    breeze_tree_destroy(tree);
}

static void sweep(void)
{
    const bool changing = workload == REACTIVE || workload == GUARD;
    for (size_t i = 0; i < count; ++i) {
        const size_t index = order[i];
        if (changing) {
            agents[index].phase = (agents[index].phase + 1u) & 31u;
        }
        breeze_status_t status;
        if (breeze_tick(instances[index], &status) != BREEZE_ERROR_NONE ||
            (status != BREEZE_RUNNING && !(workload == GUARD && status == BREEZE_SUCCESS))) {
            abort();
        }
        status_sink = status;
    }
}

UBENCH(agents, sweep)
{
    for (size_t i = 0; i < sweeps; ++i) {
        sweep();
    }
}

UBENCH_STATE();

int main(int argc, const char* const argv[])
{
    if (argc < 4) {
        fprintf(stderr, "Usage: %s WORKLOAD COUNT sequential|shuffled [ubench options]\n", argv[0]);
        return EXIT_FAILURE;
    }
    size_t kind = 0;
    while (kind < sizeof(names) / sizeof(names[0]) && strcmp(argv[1], names[kind]) != 0) {
        ++kind;
    }
    char* end;
    const unsigned long parsed = strtoul(argv[2], &end, 10);
    const bool shuffled = strcmp(argv[3], "shuffled") == 0;
    if (kind == sizeof(names) / sizeof(names[0]) || end == argv[2] || *end ||
        parsed == 0 || parsed > 100000ul ||
        (!shuffled && strcmp(argv[3], "sequential") != 0)) {
        return EXIT_FAILURE;
    }
    workload = (workload_t)kind;
    count = (size_t)parsed;
    sweeps = (MIN_TICKS + count - 1u) / count;
    /* Full phase cycles for small changing populations. */
    if ((workload == REACTIVE || workload == GUARD) && sweeps > 1u) {
        sweeps = ((sweeps + 31u) / 32u) * 32u;
    }
    if (!prepare(shuffled)) {
        cleanup();
        return EXIT_FAILURE;
    }
    for (unsigned i = 0; i < 64u; ++i) {
        sweep();
    }
    if (workload == GUARD) {
        for (size_t i = 0; i < count; ++i) {
            if (agents[i].shots == 0u || agents[i].track_aborts == 0u) {
                fprintf(stderr, "Guard warmup failed\n");
                cleanup();
                return EXIT_FAILURE;
            }
        }
    }
    printf("fixture,%zu,%zu,%zu,%zu,%zu,%zu\n", count, sweeps,
           breeze_tree_get_node_count(tree), breeze_tree_get_instance_memory_size(tree),
           sizeof(*agents), sizeof(*instances) + sizeof(*order));
    fflush(stdout);
    const int result = ubench_main(argc - 3, argv + 3);
    cleanup();
    return result;
}
