// SPDX-License-Identifier: MIT
#include "breeze.h"
#include "ubench.h"
#include <stdlib.h>

#define BREEZE_BENCH_TICKS 4096u

typedef struct {
    breeze_tree_t* tree;
    breeze_instance_t* instance;
    breeze_status_t expected;
} bench_case_t;

static bench_case_t all_8, all_64, any_64, running_8, running_64, cached_64, abort_64;
static volatile breeze_status_t status_sink;

static bool condition(void* context, const void* parameters)
{
    (void)context;
    return *(const bool*)parameters;
}

static breeze_status_t running(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    (void)state;
    return BREEZE_RUNNING;
}

static bool prepare(
    bench_case_t* item,
    unsigned terminal_count,
    unsigned running_count,
    breeze_parallel_policy_t policy
)
{
    static const bool yes = true, no = false;
    const breeze_action_desc_t action = {.tick = running};
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return false;
    }
    bool ok = breeze_builder_parallel(builder, policy);
    for (unsigned i = 0; ok && i < terminal_count; ++i) {
        ok = breeze_builder_condition(builder, condition,
            policy == BREEZE_PARALLEL_ALL ? &yes : &no);
    }
    for (unsigned i = 0; ok && i < running_count; ++i) {
        ok = breeze_builder_action(builder, &action);
    }
    if (ok && breeze_builder_end(builder)) {
        item->tree = breeze_builder_build(builder);
    }
    breeze_builder_destroy(builder);
    if (!item->tree) {
        return false;
    }
    item->instance = breeze_instance_create(item->tree, NULL);
    item->expected = running_count ? BREEZE_RUNNING :
        policy == BREEZE_PARALLEL_ALL ? BREEZE_SUCCESS : BREEZE_FAILURE;
    return item->instance != NULL;
}

static void measure_tick(bench_case_t* item)
{
    breeze_status_t status;
    if (breeze_tick(item->instance, &status) != BREEZE_ERROR_NONE ||
        status != item->expected) {
        abort();
    }
    status_sink = status;
}

static void measure_ticks(bench_case_t* item)
{
    for (unsigned i = 0; i < BREEZE_BENCH_TICKS; ++i) {
        measure_tick(item);
    }
}

static void cleanup(bench_case_t* item)
{
    breeze_instance_destroy(item->instance);
    breeze_tree_destroy(item->tree);
}

UBENCH(parallel, all_8) { measure_ticks(&all_8); }
UBENCH(parallel, all_64) { measure_ticks(&all_64); }
UBENCH(parallel, any_64) { measure_ticks(&any_64); }
UBENCH(parallel, running_8) { measure_ticks(&running_8); }
UBENCH(parallel, running_64) { measure_ticks(&running_64); }
UBENCH(parallel, cached_64) { measure_ticks(&cached_64); }
UBENCH(parallel, activate_abort_64)
{
    for (unsigned i = 0; i < BREEZE_BENCH_TICKS; ++i) {
        measure_tick(&abort_64);
        if (breeze_instance_abort(abort_64.instance) != BREEZE_ERROR_NONE) {
            abort();
        }
    }
}

UBENCH_STATE();

int main(int argc, const char* const argv[])
{
    int result = EXIT_FAILURE;
    if (prepare(&all_8, 8, 0, BREEZE_PARALLEL_ALL) &&
        prepare(&all_64, 64, 0, BREEZE_PARALLEL_ALL) &&
        prepare(&any_64, 64, 0, BREEZE_PARALLEL_ANY) &&
        prepare(&running_8, 0, 8, BREEZE_PARALLEL_ALL) &&
        prepare(&running_64, 0, 64, BREEZE_PARALLEL_ALL) &&
        prepare(&cached_64, 64, 1, BREEZE_PARALLEL_ALL) &&
        prepare(&abort_64, 0, 64, BREEZE_PARALLEL_ALL)) {
        measure_tick(&running_8);
        measure_tick(&running_64);
        measure_tick(&cached_64);
        result = ubench_main(argc, argv);
    }
    cleanup(&abort_64);
    cleanup(&cached_64);
    cleanup(&running_64);
    cleanup(&running_8);
    cleanup(&any_64);
    cleanup(&all_64);
    cleanup(&all_8);
    return result;
}
