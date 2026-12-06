// SPDX-License-Identifier: MIT
/* Linux-only phased benchmark: setup and teardown are outside each timed interval. */
#include "instance.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <malloc.h>

static size_t exits;
static volatile unsigned char sink;
static void require(bool condition)
{
    if (!condition) {
        fputs("allocation benchmark invariant failed\n", stderr);
        exit(EXIT_FAILURE);
    }
}

static bool yes(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static void touch(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    memset(state, 0x5a, 4096);
    sink = ((unsigned char*)state)[4095];
}

static void on_exit(void* context, const void* parameters, void* state, breeze_exit_reason_t reason)
{
    (void)context;
    (void)parameters;
    (void)state;
    require(reason == BREEZE_EXIT_ABORTED);
    ++exits;
}

static breeze_tree_t* build_tree(const char* kind)
{
    breeze_builder_t* builder = breeze_builder_create();
    require(builder != NULL);
    breeze_action_desc_t action = {.tick = running, .exit = on_exit};
    if (strcmp(kind, "stateless") == 0) {
        require(breeze_builder_condition(builder, yes, NULL));
    } else if (strcmp(kind, "action") == 0 || strcmp(kind, "payload") == 0) {
        if (strcmp(kind, "payload") == 0) {
            action.enter = touch;
            action.state_size = 4096;
            action.state_alignment = _Alignof(max_align_t);
        }
        require(breeze_builder_action(builder, &action));
    } else if (strcmp(kind, "wide") == 0) {
        require(breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY));
        for (size_t i = 0; i < 1024; ++i) {
            require(breeze_builder_condition(builder, yes, NULL));
        }
        require(breeze_builder_action(builder, &action));
        require(breeze_builder_end(builder));
    } else if (strcmp(kind, "parallel") == 0) {
        require(breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL));
        for (size_t i = 0; i < 64; ++i) {
            require(breeze_builder_action(builder, &action));
        }
        require(breeze_builder_end(builder));
    } else {
        require(false);
    }
    breeze_tree_t* tree = breeze_builder_build(builder);
    breeze_builder_destroy(builder);
    require(tree != NULL);
    return tree;
}

static double now_ns(void)
{
    struct timespec ts;
    require(clock_gettime(CLOCK_MONOTONIC, &ts) == 0);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
}

static void activate(breeze_instance_t* instance, bool stateless)
{
    breeze_status_t status;
    require(breeze_tick(instance, &status) == BREEZE_ERROR_NONE);
    require(status == (stateless ? BREEZE_SUCCESS : BREEZE_RUNNING));
}

static void create_population(breeze_instance_t** items, size_t count, const breeze_tree_t* tree)
{
    for (size_t i = 0; i < count; ++i) {
        items[i] = breeze_instance_create(tree, NULL);
        require(items[i] != NULL);
    }
}

static void destroy_population(breeze_instance_t** items, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        breeze_instance_destroy(items[i]);
        items[i] = NULL;
    }
}

static long rss_kib(void)
{
    FILE* file = fopen("/proc/self/smaps_rollup", "r");
    if (!file) {
        return -1;
    }
    char line[256];
    long rss = -1;
    while (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "Rss: %ld kB", &rss) == 1) {
            break;
        }
    }
    fclose(file);
    return rss;
}

int main(int argc, char** argv)
{
    require(argc == 4);
    const char* mode = argv[1];
    const char* kind = argv[2];
    char* end = NULL;
    unsigned long parsed = strtoul(argv[3], &end, 10);
    require(end != argv[3] && *end == '\0' && parsed >= 1 && parsed <= 100000);
    const size_t count = (size_t)parsed;
    const bool stateless = strcmp(kind, "stateless") == 0;
    const size_t active_count = stateless ? 0 : strcmp(kind, "parallel") == 0 ? 64 : 1;
    breeze_tree_t* tree = build_tree(kind);
    const size_t align = tree->instance_memory_alignment;
    const size_t padding = (align - sizeof(breeze_instance_t) % align) % align;
    const size_t requested = sizeof(breeze_instance_t) + padding + tree->instance_memory_size;
    breeze_instance_t** items = calloc(count, sizeof(*items));
    require(items != NULL);
    /* Fault in pointer storage before the RSS baseline. Volatile writes prevent elision. */
    for (size_t i = 0; i < count; ++i) {
        ((breeze_instance_t* volatile*)items)[i] = NULL;
    }
    printf("mode,workload,count,nodes,state_bytes,header_bytes,padding_bytes,requested_bytes,tree_requested_bytes\n");
    printf("%s,%s,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", mode, kind, count, tree->node_count,
        tree->instance_memory_size, sizeof(breeze_instance_t), padding, requested,
        sizeof(*tree) + tree->node_count * sizeof(breeze_node_t) + tree->owned_parameters_size +
        (tree->metadata ? tree->metadata->size : 0) +
        (tree->stateful_nodes ? tree->stateful_node_count * sizeof(breeze_node_index_t) : 0));
    if (strcmp(mode, "footprint") == 0) {
        const long before = rss_kib();
        create_population(items, count, tree);
        const long created = rss_kib();
        size_t usable = 0;
        for (size_t i = 0; i < count; ++i) {
            usable += malloc_usable_size(items[i]);
            activate(items[i], stateless);
        }
        const long active = rss_kib();
        destroy_population(items, count);
        require(exits == count * active_count);
        const long freed = rss_kib();
        printf("rss_before_kib,rss_created_kib,rss_active_kib,rss_freed_kib,usable_total_bytes\n");
        printf("%ld,%ld,%ld,%ld,%zu\n", before, created, active, freed, usable);
    } else {
        const bool tree_mode = strcmp(mode, "tree") == 0;
        const bool create = strcmp(mode, "create") == 0;
        const bool inactive = strcmp(mode, "destroy_inactive") == 0;
        const bool active = strcmp(mode, "destroy_active") == 0;
        const bool churn = strcmp(mode, "churn") == 0;
        require(tree_mode || create || inactive || active || churn);
        breeze_tree_t** definitions = tree_mode ? calloc(count, sizeof(*definitions)) : NULL;
        require(!tree_mode || definitions != NULL);
        printf("sample,operations,elapsed_ns\n");
        /* One discarded warm-up and seven independent timed batches per process. */
        for (size_t sample = 0; sample <= 7; ++sample) {
            exits = 0;
            if (inactive || active) {
                create_population(items, count, tree);
                if (active) {
                    for (size_t i = 0; i < count; ++i) {
                        activate(items[i], stateless);
                    }
                }
            }
            double start = now_ns();
            if (tree_mode) {
                for (size_t i = 0; i < count; ++i) {
                    definitions[i] = build_tree(kind);
                }
            } else if (create) {
                create_population(items, count, tree);
            } else if (inactive || active) {
                destroy_population(items, count);
            } else {
                for (size_t i = 0; i < count; ++i) {
                    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
                    require(instance != NULL);
                    breeze_instance_destroy(instance);
                }
            }
            double elapsed = now_ns() - start;
            if (tree_mode) {
                for (size_t i = 0; i < count; ++i) {
                    breeze_tree_destroy(definitions[i]);
                }
            } else if (create) {
                destroy_population(items, count);
            }
            require(exits == (active ? count * active_count : 0));
            require(elapsed > 0);
            if (sample != 0) {
                printf("%zu,%zu,%.0f\n", sample, count, elapsed);
            }
        }
        free(definitions);
    }
    free(items);
    breeze_tree_destroy(tree);
    return EXIT_SUCCESS;
}
