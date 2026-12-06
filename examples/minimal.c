// SPDX-License-Identifier: MIT
#include <breeze.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct {
    unsigned ticks;
} progress_t;

static void enter(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(progress_t*)state = (progress_t){0};
}

static breeze_status_t tick(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    progress_t* progress = state;
    return ++progress->ticks == 3 ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

int main(void)
{
    int result = EXIT_FAILURE;
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return result;
    }
    const breeze_action_desc_t action = {
        .enter = enter,
        .tick = tick,
        .state_size = sizeof(progress_t),
        .state_alignment = _Alignof(progress_t),
    };
    breeze_tree_t* tree = NULL;
    if (breeze_builder_action(builder, &action)) {
        tree = breeze_builder_build(builder);
    }
    if (!tree) {
        fprintf(stderr, "%s\n", breeze_error_string(breeze_builder_get_error(builder)));
    }
    breeze_builder_destroy(builder);
    if (!tree) {
        return result;
    }
    breeze_instance_t* instance = breeze_instance_create(tree, NULL);
    if (instance) {
        for (unsigned i = 0; i < 3; ++i) {
            breeze_status_t status;
            const breeze_error_t error = breeze_tick(instance, &status);
            if (error != BREEZE_ERROR_NONE) {
                fprintf(stderr, "%s\n", breeze_error_string(error));
                break;
            }
            const breeze_status_t expected = i == 2 ? BREEZE_SUCCESS : BREEZE_RUNNING;
            if (status != expected) {
                break;
            }
            puts(status == BREEZE_RUNNING ? "RUNNING" : "SUCCESS");
            if (status == BREEZE_SUCCESS) {
                result = EXIT_SUCCESS;
            }
        }
    }
    breeze_instance_destroy(instance);
    breeze_tree_destroy(tree);
    return result;
}
