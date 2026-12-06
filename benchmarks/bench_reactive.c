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

static bench_case_t sequence_8, sequence_64, selector_8, selector_64;
static bench_case_t resume_64, nested_16, memory_resume_64;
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

static bool prepare(bench_case_t* item, unsigned width, unsigned depth,
                    bool selector, bool resume, breeze_composite_policy_t policy)
{
    static const bool yes = true;
    static const bool no = false;
    const breeze_action_desc_t action = {.tick = running};
    breeze_builder_t* builder = breeze_builder_create();
    if (!builder) {
        return false;
    }

    bool ok = true;
    for (unsigned i = 0; ok && i < depth; ++i) {
        ok = selector ? breeze_builder_selector(builder, policy) :
            breeze_builder_sequence(builder, policy);
    }
    for (unsigned i = 0; ok && i < width; ++i) {
        ok = breeze_builder_condition(builder, condition, selector ? &no : &yes);
    }
    if (ok && resume) {
        ok = breeze_builder_action(builder, &action);
    }
    for (unsigned i = 0; ok && i < depth; ++i) {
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
    item->expected = resume ? BREEZE_RUNNING : selector ? BREEZE_FAILURE : BREEZE_SUCCESS;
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

UBENCH(reactive, sequence_8) { measure_ticks(&sequence_8); }
UBENCH(reactive, sequence_64) { measure_ticks(&sequence_64); }
UBENCH(reactive, selector_8) { measure_ticks(&selector_8); }
UBENCH(reactive, selector_64) { measure_ticks(&selector_64); }
UBENCH(reactive, resume_after_64) { measure_ticks(&resume_64); }
UBENCH(reactive, nested_16) { measure_ticks(&nested_16); }

UBENCH(reactive, memory_resume_after_64) { measure_ticks(&memory_resume_64); }

UBENCH_STATE();

int main(int argc, const char* const argv[])
{
    int result = EXIT_FAILURE;
    if (prepare(&sequence_8, 8, 1, false, false, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&sequence_64, 64, 1, false, false, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&selector_8, 8, 1, true, false, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&selector_64, 64, 1, true, false, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&resume_64, 64, 1, false, true, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&nested_16, 1, 16, false, false, BREEZE_COMPOSITE_REACTIVE) &&
        prepare(&memory_resume_64, 64, 1, false, true, BREEZE_COMPOSITE_MEMORY)) {
        measure_tick(&resume_64);
        measure_tick(&memory_resume_64);
        result = ubench_main(argc, argv);
    }
    cleanup(&memory_resume_64);
    cleanup(&nested_16);
    cleanup(&resume_64);
    cleanup(&selector_64);
    cleanup(&selector_8);
    cleanup(&sequence_64);
    cleanup(&sequence_8);
    return result;
}
