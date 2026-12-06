// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "ubench.h"
#include <stdlib.h>

#define BREEZE_BENCH_TICKS 4096u

typedef struct {
    breeze_tree_t* tree;
    breeze_instance_t* instance;
} bench_case_t;

static bench_case_t condition_case;
static bench_case_t success_case;
static bench_case_t running_case;
static bench_case_t inverter_case;
static volatile breeze_status_t status_sink;

static bool condition_true(void* context, const void* parameters)
{
    (void)context;
    (void)parameters;
    return true;
}

static breeze_status_t action_success(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_SUCCESS;
}

static breeze_status_t action_running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static bool prepare(bench_case_t* item, breeze_action_tick_fn action, bool invert)
{
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return false;
    }

    bool ok = !invert || breeze_builder_inverter(builder);
    if (ok && action) {
        const breeze_action_desc_t desc = {.tick = action};
        ok = breeze_builder_action(builder, &desc);
    } else if (ok) {
        ok = breeze_builder_condition(builder, condition_true, NULL);
    }
    if (ok && invert) {
        ok = breeze_builder_end(builder);
    }
    if (ok) {
        item->tree = breeze_builder_build(builder);
    }
    breeze_builder_destroy(builder);
    if (!item->tree) {
        return false;
    }
    item->instance = breeze_instance_create(item->tree, NULL);
    return item->instance != NULL;
}

static void cleanup(bench_case_t* item)
{
    breeze_instance_destroy(item->instance);
    breeze_tree_destroy(item->tree);
}

static void measure_tick(bench_case_t* item, breeze_status_t expected)
{
    breeze_status_t status;
    if (breeze_tick(item->instance, &status) != BREEZE_ERROR_NONE || status != expected) {
        abort();
    }
    status_sink = status;
}

static void measure_ticks(
    bench_case_t* item,
    breeze_status_t expected
)
{
    for (unsigned i = 0; i < BREEZE_BENCH_TICKS; ++i) {
        measure_tick(item, expected);
    }
}

UBENCH(runtime, condition)
{
    measure_ticks(&condition_case, BREEZE_SUCCESS);
}

UBENCH(runtime, immediate_action)
{
    measure_ticks(&success_case, BREEZE_SUCCESS);
}

UBENCH(runtime, running_action)
{
    measure_ticks(&running_case, BREEZE_RUNNING);
}

UBENCH(runtime, inverter_condition)
{
    measure_ticks(&inverter_case, BREEZE_FAILURE);
}

UBENCH_STATE();

int main(int argc, const char* const argv[])
{
    int result = EXIT_FAILURE;
    if (prepare(&condition_case, NULL, false) &&
        prepare(&success_case, action_success, false) &&
        prepare(&running_case, action_running, false) &&
        prepare(&inverter_case, NULL, true)) {
        /* Activate once so the running benchmark measures continuation. */
        measure_tick(&running_case, BREEZE_RUNNING);
        result = ubench_main(argc, argv);
    }
    cleanup(&inverter_case);
    cleanup(&running_case);
    cleanup(&success_case);
    cleanup(&condition_case);
    return result;
}
