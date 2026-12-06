// SPDX-License-Identifier: MIT
#include "breeze_visualize.h"

#include <stdio.h>
#include <string.h>

static bool visible(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t attack(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static bool write_file(void* context, const char* data, size_t size)
{
    return fwrite(data, 1, size, context) == size;
}

int main(int argc, char** argv)
{
    const bool dot = argc == 2 && strcmp(argv[1], "--dot") == 0;
    if (argc > 2 || (argc == 2 && !dot)) {
        fprintf(stderr, "Usage: %s [--dot]\n", argv[0]);
        return 1;
    }
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return 1;
    }
    const breeze_action_desc_t desc = {.tick = attack};
    const bool ok = breeze_builder_sequence(builder, BREEZE_COMPOSITE_MEMORY)
        && breeze_builder_set_node_name(builder, "Combat")
        && breeze_builder_parallel(builder, BREEZE_PARALLEL_ALL)
        && breeze_builder_set_node_name(builder, "PrepareAttack")
        && breeze_builder_condition(builder, visible, NULL)
        && breeze_builder_set_node_name(builder, "EnemyVisible")
        && breeze_builder_timeout(builder, 5)
        && breeze_builder_set_node_name(builder, "AttackBudget")
        && breeze_builder_action(builder, &desc)
        && breeze_builder_set_node_name(builder, "Attack")
        && breeze_builder_end(builder)
        && breeze_builder_end(builder)
        && breeze_builder_end(builder);
    breeze_tree_t* tree = ok ? breeze_builder_build(builder) : NULL;
    breeze_builder_destroy(builder);
    if (!tree) {
        return 1;
    }
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    breeze_status_t status;
    bool success = instance && breeze_tick(instance, &status) == BREEZE_ERROR_NONE
        && status == BREEZE_RUNNING
        && breeze_instance_visualize(instance, dot ? BREEZE_VISUALIZE_DOT : BREEZE_VISUALIZE_TEXT,
            write_file, stdout) == BREEZE_ERROR_NONE;
    if (fflush(stdout) != 0) {
        success = false;
    }
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    return success ? 0 : 1;
}
