// SPDX-License-Identifier: MIT
#include "advanced_guard_model.h"
#include <breeze_visualize.h>
#include <string.h>

typedef enum {
    BEHAVIOR_RETREAT,
    BEHAVIOR_COMBAT,
    BEHAVIOR_SEARCH,
    BEHAVIOR_PATROL,
    BEHAVIOR_IDLE,
    BEHAVIOR_COUNT,
} behavior_kind_t;

typedef struct {
    breeze_tree_t* trees[BEHAVIOR_COUNT];
} behavior_library_t;

typedef void (*build_fn)(breeze_builder_t*, bool);

static void destroy_behaviors(behavior_library_t* library)
{
    for (size_t i = 0; i < BEHAVIOR_COUNT; ++i) {
        breeze_tree_destroy(library->trees[i]);
        library->trees[i] = NULL;
    }
}

static bool create_behaviors(behavior_library_t* library)
{
    const build_fn builds[] = {
        build_retreat, build_combat, build_search, build_patrol, build_idle,
    };
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) return false;
    for (size_t i = 0; i < BEHAVIOR_COUNT; ++i) {
        builds[i](builder, true);
        library->trees[i] = breeze_builder_build(builder);
        if (!library->trees[i]) {
            fprintf(stderr, "Behavior construction: %s\n",
                breeze_error_string(breeze_builder_get_error(builder)));
            breeze_builder_destroy(builder);
            destroy_behaviors(library);
            return false;
        }
        breeze_builder_reset(builder);
    }
    breeze_builder_destroy(builder);
    return true;
}

typedef struct {
    const char* name;
    size_t count;
    behavior_kind_t behaviors[BEHAVIOR_COUNT];
    size_t nodes;
} archetype_t;

static const archetype_t archetypes[] = {
    {"Guard", 5, {BEHAVIOR_RETREAT, BEHAVIOR_COMBAT, BEHAVIOR_SEARCH,
                  BEHAVIOR_PATROL, BEHAVIOR_IDLE}, 32},
    {"Berserker", 2, {BEHAVIOR_COMBAT, BEHAVIOR_IDLE}, 14},
    {"Scout", 4, {BEHAVIOR_RETREAT, BEHAVIOR_SEARCH, BEHAVIOR_PATROL,
                  BEHAVIOR_IDLE}, 20},
};

enum { ARCHETYPE_COUNT = sizeof(archetypes) / sizeof(archetypes[0]) };

static breeze_tree_t* create_archetype(
    const behavior_library_t* library,
    const archetype_t* archetype
)
{
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) return NULL;
    breeze_builder_selector(builder, BREEZE_COMPOSITE_REACTIVE);
    breeze_builder_set_node_name(builder, archetype->name);
    for (size_t i = 0; i < archetype->count; ++i) {
        breeze_builder_append_tree(builder, library->trees[archetype->behaviors[i]]);
    }
    breeze_builder_end(builder);
    breeze_tree_t* tree = breeze_builder_build(builder);
    if (!tree) {
        fprintf(stderr, "%s construction: %s\n", archetype->name,
            breeze_error_string(breeze_builder_get_error(builder)));
    }
    breeze_builder_destroy(builder);
    return tree;
}

static bool write_file(void* context, const char* data, size_t size)
{
    return fwrite(data, 1, size, context) == size;
}

static const char* status_name(breeze_status_t status)
{
    switch (status) {
    case BREEZE_SUCCESS: return "SUCCESS";
    case BREEZE_FAILURE: return "FAILURE";
    case BREEZE_RUNNING: return "RUNNING";
    }
    return "INVALID";
}

/* Deliberately checked in Release builds. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "Check failed at line %d: %s\n", __LINE__, #expr); \
    goto cleanup; } } while (0)

int main(int argc, char** argv)
{
    int result = EXIT_FAILURE;
    size_t export_index = ARCHETYPE_COUNT;
    bool export_state = false;
    if (argc != 1) {
        if (argc != 3 || (strcmp(argv[1], "--dot") && strcmp(argv[1], "--state-dot"))) {
            fprintf(stderr, "Usage: %s [--dot|--state-dot Guard|Berserker|Scout]\n", argv[0]);
            return EXIT_FAILURE;
        }
        export_state = strcmp(argv[1], "--state-dot") == 0;
        for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
            if (strcmp(argv[2], archetypes[i].name) == 0) export_index = i;
        }
        if (export_index == ARCHETYPE_COUNT) {
            fprintf(stderr, "Unknown archetype: %s\n", argv[2]);
            return EXIT_FAILURE;
        }
    }

    behavior_library_t library = {0};
    breeze_tree_t* trees[ARCHETYPE_COUNT] = {0};
    breeze_instance_t* instances[ARCHETYPE_COUNT] = {0};
    guard_t agents[ARCHETYPE_COUNT] = {0};
    CHECK(create_behaviors(&library));
    for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
        trees[i] = create_archetype(&library, &archetypes[i]);
        CHECK(trees[i]);
    }
    /* All owned parameters and names in the archetypes are independent. */
    destroy_behaviors(&library);
    for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
        CHECK(breeze_tree_get_node_count(trees[i]) == archetypes[i].nodes);
        breeze_node_info_t root;
        CHECK(breeze_tree_inspect_node(trees[i], 0, &root) == BREEZE_ERROR_NONE);
        CHECK(root.name && strcmp(root.name, archetypes[i].name) == 0);
        size_t child = 1;
        const char* names[] = {"EmergencyRetreat", "Combat", "Search", "Patrol", "Idle"};
        for (size_t j = 0; j < archetypes[i].count; ++j) {
            breeze_node_info_t info;
            CHECK(breeze_tree_inspect_node(trees[i], child, &info) == BREEZE_ERROR_NONE);
            CHECK(info.name && strcmp(info.name, names[archetypes[i].behaviors[j]]) == 0);
            child = info.subtree_end;
        }
        CHECK(child == root.subtree_end);
    }
    if (export_index < ARCHETYPE_COUNT && !export_state) {
        CHECK(breeze_tree_visualize(trees[export_index], BREEZE_VISUALIZE_DOT,
            write_file, stdout) == BREEZE_ERROR_NONE);
        CHECK(fflush(stdout) == 0);
        result = EXIT_SUCCESS;
        goto cleanup;
    }
    for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
        agents[i].name = archetypes[i].name;
        agents[i].chance_sample = 0;
        agents[i].wait_sample = UINT32_C(0x80000000);
        instances[i] = breeze_instance_create(trees[i], &agents[i]);
        CHECK(instances[i]);
        if (!export_state) {
            printf("%s: %zu nodes, %zu state bytes\n", agents[i].name,
                breeze_tree_get_node_count(trees[i]),
                breeze_tree_get_instance_memory_size(trees[i]));
        }
    }
    /* Same inputs and random samples; differences follow from composition. */
    const struct {
        double time;
        bool critical, visible, remembered, animation_done;
    } frames[] = {
        {0.0, false, false, false, false},
        {1.0, false, true, false, false},
        {2.0, false, true, false, true},
        {3.0, true, true, false, false},
        {4.0, false, false, true, false},
        {5.0, false, false, false, false},
        {6.0, false, false, false, false},
        {7.0, false, true, false, false},
    };
    for (size_t frame = 0; frame < sizeof(frames)/sizeof(frames[0]); ++frame) {
        for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
            guard_t* g = &agents[i];
            g->time = frames[frame].time;
            g->critical = frames[frame].critical;
            g->visible = frames[frame].visible;
            /* Remembered location is acquired at frame 4; search clears it. */
            if (frames[frame].remembered) g->remembered = true;
            g->animation_done = frames[frame].animation_done;
            breeze_status_t status;
            CHECK(breeze_tick(instances[i], &status) == BREEZE_ERROR_NONE);
            CHECK(!g->lifecycle_error);
            if (!export_state) {
                printf("%3.0f %-9s %-7s retreat=%u special=%u/%u normal=%u search=%u path=%u idle=%u\n",
                    g->time, g->name, status_name(status), g->ticks[RETREAT],
                    g->ticks[SPECIAL_START], g->ticks[SPECIAL_DONE], g->ticks[NORMAL],
                    g->ticks[SEARCH], g->ticks[PATH], g->ticks[IDLE]);
            }
        }
        if (frame == 0) {
            CHECK(agents[0].ticks[PATH] == 1 && agents[2].ticks[PATH] == 1);
            CHECK(agents[1].active[IDLE]);
        } else if (frame == 2) {
            CHECK(agents[0].ticks[SPECIAL_DONE] == 1 && agents[1].ticks[SPECIAL_DONE] == 1);
            CHECK(agents[2].chance_draws == 0);
        } else if (frame == 3) {
            CHECK(agents[0].active[RETREAT] && agents[2].active[RETREAT]);
            CHECK(agents[1].ticks[NORMAL] == 1 && agents[1].ticks[RETREAT] == 0);
        } else if (frame == 4) {
            CHECK(agents[0].aborts[RETREAT] == 1 && agents[2].aborts[RETREAT] == 1);
            CHECK(agents[0].ticks[SEARCH] == 1 && agents[2].ticks[SEARCH] == 1);
            CHECK(agents[1].active[IDLE]);
        } else if (frame == 6) {
            CHECK(!agents[0].remembered && !agents[2].remembered);
        } else if (frame == 7) {
            CHECK(agents[0].ticks[SPECIAL_START] == 2 && agents[1].ticks[SPECIAL_START] == 2);
        }
    }
    CHECK(agents[1].ticks[PATH] == 0 && agents[1].ticks[SEARCH] == 0);
    CHECK(agents[2].ticks[SPECIAL_START] == 0 && agents[2].ticks[NORMAL] == 0);
    if (export_state) {
        CHECK(breeze_instance_visualize(instances[export_index], BREEZE_VISUALIZE_DOT,
            write_file, stdout) == BREEZE_ERROR_NONE);
    } else {
        puts("\nFinal retained execution state:");
        for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
            CHECK(breeze_instance_visualize(instances[i], BREEZE_VISUALIZE_TEXT,
                write_file, stdout) == BREEZE_ERROR_NONE);
        }
    }
    for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
        CHECK(breeze_instance_abort(instances[i]) == BREEZE_ERROR_NONE);
        CHECK(!agents[i].lifecycle_error);
        for (size_t k = 0; k < ACTION_COUNT; ++k) {
            CHECK(!agents[i].active[k] && agents[i].enters[k] == agents[i].exits[k]);
        }
    }
    if (!export_state) puts("Modular behavior scenario passed");
    CHECK(fflush(stdout) == 0);
    result = EXIT_SUCCESS;
cleanup:
    for (size_t i = 0; i < ARCHETYPE_COUNT; ++i) {
        breeze_instance_destroy(instances[i]);
        breeze_tree_destroy(trees[i]);
    }
    destroy_behaviors(&library);
    return result;
}
