// SPDX-License-Identifier: MIT
#include "breeze_std.h"
#include "builder.h"

#include <math.h>

typedef struct {
    double started;
    double previous;
    double duration;
    bool initialized;
} wait_state_t;

static bool valid_number(double value)
{
    return isfinite(value) && value >= 0.0;
}

static double unit_random(breeze_std_random_fn random, void* context, const void* parameters)
{
    return (double)random(context, parameters) * 0x1p-32;
}

static breeze_status_t wait_until(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t wait_while(void* context, const void* parameters, void* state)
{
    (void)state;
    const breeze_std_predicate_t* config = parameters;
    return config->predicate(context, config->parameters) ? BREEZE_RUNNING : BREEZE_SUCCESS;
}

static bool random_chance(void* context, const void* parameters)
{
    const breeze_std_random_chance_t* config = parameters;
    if (config->probability == 0.0) {
        return false;
    }
    if (config->probability == 1.0) {
        return true;
    }
    return unit_random(config->random, context, config->parameters) < config->probability;
}

static void enter_wait(void* context, const void* parameters, void* state)
{
    (void)context;
    (void)parameters;
    *(wait_state_t*)state = (wait_state_t){0};
}

static breeze_status_t advance_wait(wait_state_t* state, double now)
{
    if (!valid_number(now) || now < state->previous) {
        return BREEZE_FAILURE;
    }
    state->previous = now;
    return now - state->started >= state->duration ? BREEZE_SUCCESS : BREEZE_RUNNING;
}

static breeze_status_t wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_wait_time_t* config = parameters;
    wait_state_t* state = memory;
    const double now = config->clock(context, config->parameters);
    if (!state->initialized) {
        if (!valid_number(now)) {
            return BREEZE_FAILURE;
        }
        *state = (wait_state_t){.started = now, .previous = now,
            .duration = config->duration, .initialized = true};
    }
    return advance_wait(state, now);
}

static breeze_status_t random_wait_time(void* context, const void* parameters, void* memory)
{
    const breeze_std_random_wait_time_t* config = parameters;
    wait_state_t* state = memory;
    const double now = config->clock(context, config->clock_parameters);
    if (!state->initialized) {
        if (!valid_number(now)) {
            return BREEZE_FAILURE;
        }
        double duration = config->minimum;
        if (config->minimum != config->maximum) {
            const double u = unit_random(config->random, context, config->random_parameters);
            duration += (config->maximum - config->minimum) * u;
            if (duration > config->maximum) {
                duration = config->maximum;
            }
        }
        *state = (wait_state_t){.started = now, .previous = now,
            .duration = duration, .initialized = true};
    }
    return advance_wait(state, now);
}

static bool append_wait_predicate(
    breeze_builder_t* builder,
    const breeze_std_predicate_t* config,
    breeze_action_tick_fn tick
)
{
    if (!config || !config->predicate) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    const breeze_action_desc_t desc = {.tick = tick, .parameters = config};
    return breeze_builder_action_copy(builder, &desc, sizeof(*config));
}

bool breeze_builder_wait_until(breeze_builder_t* builder, const breeze_std_predicate_t* config)
{
    return append_wait_predicate(builder, config, wait_until);
}

bool breeze_builder_wait_while(breeze_builder_t* builder, const breeze_std_predicate_t* config)
{
    return append_wait_predicate(builder, config, wait_while);
}

bool breeze_builder_random_chance(breeze_builder_t* builder, const breeze_std_random_chance_t* config)
{
    if (!config || !config->random || !valid_number(config->probability) || config->probability > 1.0) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return breeze_builder_condition_copy(builder, random_chance, config, sizeof(*config));
}

static bool append_timed_wait(breeze_builder_t* builder, const void* config, size_t size, breeze_action_tick_fn tick)
{
    const breeze_action_desc_t desc = {
        .enter = enter_wait,
        .tick = tick,
        .parameters = config,
        .state_size = sizeof(wait_state_t),
        .state_alignment = _Alignof(wait_state_t),
    };
    return breeze_builder_action_copy(builder, &desc, size);
}

bool breeze_builder_wait_time(breeze_builder_t* builder, const breeze_std_wait_time_t* config)
{
    if (!config || !config->clock || !valid_number(config->duration)) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append_timed_wait(builder, config, sizeof(*config), wait_time);
}

bool breeze_builder_random_wait_time(breeze_builder_t* builder, const breeze_std_random_wait_time_t* config)
{
    if (!config || !config->clock || !config->random || !valid_number(config->minimum) ||
        !valid_number(config->maximum) || config->minimum > config->maximum) {
        return breeze_builder_fail(builder, BREEZE_ERROR_INVALID_ARGUMENT);
    }
    return append_timed_wait(builder, config, sizeof(*config), random_wait_time);
}
